#include "aiformat/utf8bom/utf8bom.h"

#include "aiformat/common/atomic_write_file.h"
#include "aiformat/common/boundary.h"
#include "aiformat/common/file_io.h"
#include "aiformat/common/macros.h"
#include "aiformat/common/path_utf8.h"
#include "aiformat/common/text.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <system_error>
#include <utility>

namespace aiformat::utf8bom {

namespace {

using common::CommonError;
using common::CommonExpected;

constexpr std::array<std::string_view, 17> kDefaultExtensions = {
    ".c",   ".cpp", ".h",   ".hpp", ".cc",  ".cxx", ".hxx", ".cs",  ".ts",
    ".tsx", ".js",  ".jsx", ".mjs", ".mts", ".rs",  ".py",  ".java"};

// 中を辿らないディレクトリ。このほかに、名前が `.` で始まるものも辿らない。
constexpr std::array<std::string_view, 6> kSkippedDirectories = {
    "node_modules", "build", "dist", "out", "target", "__pycache__"};

void add_unique(std::vector<std::string>& values, std::string value) {
    if (std::ranges::find(values, value) == values.end()) values.push_back(std::move(value));
}

// `--ext` の値を読む。Node 版の `value.split(",").map((e) => e.startsWith(".") ? e : "." + e)`
// を Set に入れたものと同じ (空の要素は `.` になる)。
[[nodiscard]] std::vector<std::string> split_extensions(std::string_view value) {
    std::vector<std::string> extensions;
    std::size_t begin = 0;
    while (true) {
        const std::size_t comma = value.find(',', begin);
        const std::string_view element = value.substr(
            begin, comma == std::string_view::npos ? std::string_view::npos : comma - begin);
        add_unique(extensions,
                   element.starts_with('.') ? std::string(element) : "." + std::string(element));
        if (comma == std::string_view::npos) break;
        begin = comma + 1;
    }
    return extensions;
}

// 表示用の文字列。POSIX のパスは UTF-8 とは限らないので、不正なバイト列は U+FFFD にする。
[[nodiscard]] std::string display(const std::filesystem::path& path) {
    return common::to_well_formed_utf8(common::path_to_utf8(path));
}

// path.resolve と同じ: 絶対パスにして `.` と `..` を字句だけで畳み、末尾の区切りを落とす。
[[nodiscard]] CommonExpected<std::filesystem::path> resolve_directory(std::string_view utf8) {
    std::error_code error;
    std::filesystem::path resolved = std::filesystem::absolute(common::path_from_utf8(utf8), error);
    if (error)
        return common::make_failure(CommonError::InvalidArgument, "Cannot resolve the directory.");
    resolved = resolved.lexically_normal();
    if (!resolved.has_filename() && resolved.has_relative_path()) resolved = resolved.parent_path();
    return resolved;
}

struct DirectoryEntry {
    std::string name{};
    std::filesystem::path path{};
    std::filesystem::file_type type = std::filesystem::file_type::unknown;
};

// 1 つのディレクトリの中身を、名前のバイト列の昇順で返す (結果を実行環境によらず同じ順にする)。
// シンボリックリンクは辿らず、symlink として返す。
[[nodiscard]] CommonExpected<std::vector<DirectoryEntry>> read_directory(
    const std::filesystem::path& directory) {
    std::vector<DirectoryEntry> entries;
    std::error_code error;
    std::filesystem::directory_iterator iterator(directory, error);
    const std::filesystem::directory_iterator end;
    while (!error && iterator != end) {
        std::error_code status_error;
        const std::filesystem::file_status status = iterator->symlink_status(status_error);
        entries.push_back(DirectoryEntry{
            .name = common::path_to_utf8(iterator->path().filename()),
            .path = iterator->path(),
            .type = status_error ? std::filesystem::file_type::unknown : status.type()});
        iterator.increment(error);
    }
    if (error) return common::make_failure(CommonError::FileReadFailed);
    std::ranges::sort(entries, {}, &DirectoryEntry::name);
    return entries;
}

[[nodiscard]] bool is_skipped_directory(std::string_view name) noexcept {
    return name.starts_with('.') ||
           std::ranges::find(kSkippedDirectories, name) != kSkippedDirectories.end();
}

// 1 回の実行。ディレクトリを辿りながら変換し、結果を数える。
class Conversion {
public:
    Conversion(const Options& options, const std::filesystem::path& directory,
               const Console& console, const FileAccess& files)
        : options_(options),
          console_(console),
          files_(files),
          directory_text_(display(directory)) {}

    // directory 以下を変換する。失敗 (FileReadFailed) は、読めないディレクトリがあったとき。
    // そのディレクトリは unreadable_directory() で分かる。
    [[nodiscard]] CommonExpected<void> walk(const std::filesystem::path& directory) {
        CommonExpected<std::vector<DirectoryEntry>> entries = read_directory(directory);
        if (!entries) {
            unreadable_directory_ = display(directory);
            return common::Unexpected(std::move(entries).error());
        }
        for (const DirectoryEntry& entry : *entries) {
            if (entry.type == std::filesystem::file_type::directory) {
                if (is_skipped_directory(entry.name)) continue;
                CommonExpected<void> walked = walk(entry.path);
                if (!walked) return walked;
            } else if (entry.type == std::filesystem::file_type::regular) {
                if (std::ranges::find(options_.extensions, lowercase_extension(entry.name)) ==
                    options_.extensions.end()) {
                    continue;
                }
                convert(entry.path);
            }
        }
        return {};
    }

    [[nodiscard]] const std::string& unreadable_directory() const noexcept {
        return unreadable_directory_;
    }

    void print_summary() const {
        std::string summary = "\n--- Summary ---\n";
        summary.append("  Scanned:   ").append(std::to_string(scanned_)).append("\n");
        summary.append("  Converted: ").append(std::to_string(converted_)).append("\n");
        summary.append("  Skipped:   ").append(std::to_string(skipped_)).append(" (already BOM)\n");
        if (!failed_files_.empty()) {
            summary.append("  Errors:    ")
                .append(std::to_string(failed_files_.size()))
                .append("\n");
            for (const std::string& file : failed_files_)
                summary.append("    - ").append(file).append("\n");
        }
        console_.out(summary);
    }

private:
    void convert(const std::filesystem::path& path) {
        ++scanned_;
        const std::string shown = display(path);
        const CommonExpected<std::string> bytes = files_.read(path);
        if (!bytes) return fail(shown, bytes.error().message);

        const bool already_bom = has_bom(*bytes);
        if (already_bom && !options_.force) {
            ++skipped_;
            return;
        }
        if (options_.dry_run) {
            console_.out("  [convert] " + shown +
                         (already_bom ? " (already BOM, --force)\n" : " (needs BOM)\n"));
            ++converted_;
            return;
        }

        // atomic_write_file は新しいファイルを作って置き換えるので、元のファイルの許可ビットを
        // 写し直す (Node 版は同じファイルに上書きするので、許可ビットが変わらない)。
        std::error_code status_error;
        const std::filesystem::perms permissions =
            std::filesystem::status(path, status_error).permissions();
        if (status_error) return fail(shown, "Cannot read the file permissions.");
        const CommonExpected<void> written = files_.write(path, with_bom(*bytes));
        if (!written) return fail(shown, written.error().message);
        std::error_code permissions_error;
        std::filesystem::permissions(path, permissions, permissions_error);
        if (permissions_error) return fail(shown, "Cannot restore the file permissions.");

        ++converted_;
        console_.out("  \xE2\x9C\x93 " + relative(shown) + "\n"); // U+2713 CHECK MARK
    }

    void fail(const std::string& shown, const std::string& message) {
        failed_files_.push_back(shown);
        console_.err("  \xE2\x9C\x97 " + shown + ": " + message + "\n"); // U+2717 BALLOT X
    }

    // 走査の起点からの相対パス (表示用)。
    [[nodiscard]] std::string relative(const std::string& shown) const {
        if (!shown.starts_with(directory_text_)) return shown;
        std::size_t prefix = directory_text_.size();
        // 起点が区切りで終わるのはルート (`/`、`C:\`) だけ。それ以外は区切り 1 文字ぶんも落とす。
        const bool ends_with_separator =
            !directory_text_.empty() &&
            (directory_text_.back() == '/' || directory_text_.back() == '\\');
        if (!ends_with_separator && prefix < shown.size()) ++prefix;
        return shown.substr(prefix);
    }

    const Options& options_;
    const Console& console_;
    const FileAccess& files_;
    std::string directory_text_;
    std::string unreadable_directory_{};
    std::uint64_t scanned_ = 0;
    std::uint64_t converted_ = 0;
    std::uint64_t skipped_ = 0;
    std::vector<std::string> failed_files_{};
};

[[nodiscard]] std::string join(std::span<const std::string> values, std::string_view separator) {
    std::string joined;
    bool first = true;
    for (const std::string& value : values) {
        if (!first) joined.append(separator);
        joined.append(value);
        first = false;
    }
    return joined;
}

[[nodiscard]] CommonExpected<int> run_guarded(std::span<const std::string> arguments,
                                              const Console& console, const FileAccess& files) {
    const CommonExpected<Options> options = parse_options(arguments);
    if (!options) {
        if (options.error().code != CommonError::InvalidArgument)
            return common::Unexpected(options.error());
        console.err(std::string(kUsage) + "\n");
        return 1;
    }

    const CommonExpected<std::filesystem::path> directory = resolve_directory(options->directory);
    if (!directory) {
        console.err("Error: " + options->directory + " does not exist\n");
        return 1;
    }
    const std::string directory_text = display(*directory);
    std::error_code status_error;
    const std::filesystem::file_status status = std::filesystem::status(*directory, status_error);
    if (!std::filesystem::is_directory(status)) {
        // Node 版と同じく、stat できないものは理由を問わず「無い」と言う。
        console.err(
            "Error: " + directory_text +
            (std::filesystem::exists(status) ? " is not a directory\n" : " does not exist\n"));
        return 1;
    }

    std::string header = "utf8bom: scanning " + directory_text + "\n";
    header.append("  Extensions: ").append(join(options->extensions, ", ")).append("\n");
    if (options->dry_run) header.append("  Mode: dry-run (no changes)\n");
    header.append("\n");
    console.out(header);

    Conversion conversion(*options, *directory, console, files);
    const CommonExpected<void> walked = conversion.walk(*directory);
    if (!walked) {
        // Node 版は readdir の例外で止まり、集計を出さずに終了コード 1 で終わる。
        console.err("Error: cannot read directory " + conversion.unreadable_directory() + "\n");
        return 1;
    }
    conversion.print_summary();
    return 0;
}

} // namespace

std::vector<std::string> default_extensions() {
    return {kDefaultExtensions.begin(), kDefaultExtensions.end()};
}

common::CommonExpected<Options> parse_options(std::span<const std::string> arguments) noexcept {
    return common::guard_boundary(CommonError::Internal, [&]() -> CommonExpected<Options> {
        Options options;
        bool extensions_given = false;
        for (std::size_t index = 0; index < arguments.size(); ++index) {
            const std::string& argument = arguments[index];
            if (argument == "--dry-run") {
                options.dry_run = true;
            } else if (argument == "--force") {
                options.force = true;
            } else if (argument == "--ext" && index + 1 < arguments.size()) {
                ++index;
                options.extensions = split_extensions(arguments[index]);
                extensions_given = true;
            } else if (!argument.starts_with("--")) {
                options.directory = argument;
            }
        }
        if (options.directory.empty())
            return common::make_failure(CommonError::InvalidArgument, "A directory is required.");
        if (!extensions_given) options.extensions = default_extensions();
        return options;
    });
}

std::string lowercase_extension(std::string_view name) {
    if (name == "..") return {};
    const std::size_t dot = name.rfind('.');
    if (dot == std::string_view::npos || dot == 0) return {};
    return common::to_lower(name.substr(dot));
}

bool has_bom(std::string_view bytes) noexcept { return bytes.starts_with(kBom); }

std::string with_bom(std::string_view bytes) {
    const std::string_view content = has_bom(bytes) ? bytes.substr(kBom.size()) : bytes;
    std::string output;
    output.reserve(kBom.size() + content.size());
    output.append(kBom).append(content);
    return output;
}

FileAccess default_file_access() {
    return FileAccess{
        .read = [](const std::filesystem::path& path) { return common::read_file(path); },
        .write = [](const std::filesystem::path& path,
                    std::string_view bytes) { return common::atomic_write_file(path, bytes); }};
}

common::CommonExpected<int> run(std::span<const std::string> arguments, const Console& console,
                                const FileAccess& files) noexcept {
    AIFORMAT_EXPECTS(static_cast<bool>(console.out));
    AIFORMAT_EXPECTS(static_cast<bool>(console.err));
    AIFORMAT_EXPECTS(static_cast<bool>(files.read));
    AIFORMAT_EXPECTS(static_cast<bool>(files.write));
    return common::guard_boundary(CommonError::Internal, [&]() -> CommonExpected<int> {
        return run_guarded(arguments, console, files);
    });
}

common::CommonExpected<int> run(std::span<const std::string> arguments,
                                const Console& console) noexcept {
    return common::guard_boundary(CommonError::Internal, [&]() -> CommonExpected<int> {
        return run(arguments, console, default_file_access());
    });
}

} // namespace aiformat::utf8bom
