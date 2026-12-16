#include "aiformat/repo_status/repo_status.h"

#include "aiformat/common/arguments.h"
#include "aiformat/common/boundary.h"
#include "aiformat/common/json.h"
#include "aiformat/common/macros.h"
#include "aiformat/common/path_utf8.h"
#include "aiformat/common/process.h"
#include "aiformat/common/text.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <system_error>
#include <utility>

namespace aiformat::repo_status {

namespace {

using common::CommonError;
using common::CommonExpected;
using common::Json;

// git 1 回ぶんの待ち時間の上限。Node 版には上限が無い。大きなリポジトリの `git status` が
// 終わるだけの長さにしてある。
constexpr std::chrono::minutes kGitTimeout{5};

// 端末の色 (ANSI)。
constexpr std::string_view kGreen = "\x1b[32m";
constexpr std::string_view kYellow = "\x1b[33m";
constexpr std::string_view kRed = "\x1b[31m";
constexpr std::string_view kCyan = "\x1b[36m";
constexpr std::string_view kMagenta = "\x1b[35m";
constexpr std::string_view kGray = "\x1b[90m";
constexpr std::string_view kReset = "\x1b[0m";

constexpr std::size_t kNameWidth = 22;
constexpr std::size_t kBranchWidth = 30;
// -v で種類ごとに表示するファイルの数の上限。
constexpr std::size_t kMaxListedFiles = 10;

// 表示用の文字列。POSIX のパスは UTF-8 とは限らないので、不正なバイト列は U+FFFD にする。
[[nodiscard]] std::string display(const std::filesystem::path& path) {
    return common::to_well_formed_utf8(common::path_to_utf8(path));
}

// Node 版の git() に当たる。shell を通さずに git を呼び、標準出力を UTF-8 として返す。
// 起動できない・0 以外で終わった・時間切れのときは空文字列 (Node 版は例外を握って "" を返す)。
[[nodiscard]] std::string git_output(const std::string& directory,
                                     std::span<const std::string> arguments) {
    const CommonExpected<common::ProcessResult> result = common::run_process(
        "git", arguments,
        common::ProcessOptions{.working_directory = directory, .timeout = kGitTimeout});
    if (!result || result->exit_code != 0) return {};
    return common::to_well_formed_utf8(result->standard_output);
}

// String.prototype.padEnd(width) と同じ (幅は UTF-16 の単位で数える)。
[[nodiscard]] std::string pad_end(std::string_view text, std::size_t width) {
    std::string padded(text);
    const std::size_t length = common::utf16_length(text);
    if (length < width) padded.append(width - length, ' ');
    return padded;
}

// text.split(/\s+/) と同じ (text は trim 済みで、空ではない)。
[[nodiscard]] std::vector<std::string_view> split_whitespace(std::string_view text) {
    std::vector<std::string_view> parts;
    std::size_t part_begin = 0;
    std::size_t offset = 0;
    while (offset < text.size()) {
        const common::DecodedCodePoint decoded = common::decode_utf8(text, offset);
        if (!common::is_js_whitespace(decoded.code_point)) {
            offset += decoded.length;
            continue;
        }
        parts.push_back(text.substr(part_begin, offset - part_begin));
        while (offset < text.size()) {
            const common::DecodedCodePoint next = common::decode_utf8(text, offset);
            if (!common::is_js_whitespace(next.code_point)) break;
            offset += next.length;
        }
        part_begin = offset;
    }
    parts.push_back(text.substr(part_begin));
    return parts;
}

[[nodiscard]] std::uint64_t count_or_zero(std::string_view text) noexcept {
    return common::parse_non_negative_integer(text).value_or(0);
}

// path.resolve と同じ: 絶対パスにして `.` と `..` を字句だけで畳み、末尾の区切りを落とす。
[[nodiscard]] CommonExpected<std::filesystem::path> resolve_directory(std::string_view utf8) {
    std::error_code error;
    std::filesystem::path resolved = std::filesystem::absolute(common::path_from_utf8(utf8), error);
    if (error)
        return common::make_failure(CommonError::InvalidArgument,
                                    "Cannot resolve the workspace root.");
    resolved = resolved.lexically_normal();
    if (!resolved.has_filename() && resolved.has_relative_path()) resolved = resolved.parent_path();
    return resolved;
}

void append_flag(std::string& flags, std::string_view color, std::string_view label,
                 std::uint64_t count) {
    if (count == 0) return;
    if (!flags.empty()) flags.append(" ");
    flags.append(color).append(label).append(std::to_string(count)).append(kReset);
}

void append_files(std::string& text, std::string_view color, std::string_view mark,
                  std::span<const std::string> files) {
    for (const std::string& file : files.first(std::min(files.size(), kMaxListedFiles))) {
        text.append("    ").append(color).append(mark).append(" ").append(file);
        text.append(kReset).append("\n");
    }
}

void append_repository(std::string& text, const RepositoryStatus& repository, bool verbose) {
    std::string status;
    if (repository.clean()) {
        status.append(kGreen).append("clean").append(kReset);
    } else {
        append_flag(status, kGreen, "S:", repository.files.staged.size());
        append_flag(status, kYellow, "M:", repository.files.modified.size());
        append_flag(status, kRed, "U:", repository.files.untracked.size());
        append_flag(status, kCyan, "\xE2\x86\x91", repository.tracking.ahead);     // U+2191 ↑
        append_flag(status, kMagenta, "\xE2\x86\x93", repository.tracking.behind); // U+2193 ↓
    }

    const bool is_main = repository.branch == "main";
    text.append("  ").append(pad_end(repository.name, kNameWidth)).append(" ");
    if (!is_main) text.append(kYellow);
    text.append(pad_end(repository.branch, kBranchWidth));
    if (!is_main) text.append(kReset);
    text.append(" ").append(status).append("\n");

    if (!verbose || repository.clean()) return;
    const ChangedFiles& files = repository.files;
    append_files(text, kGreen, "+", files.staged);
    append_files(text, kYellow, "~", files.modified);
    append_files(text, kRed, "?", files.untracked);
    const std::size_t total = files.staged.size() + files.modified.size() + files.untracked.size();
    const std::size_t shown = std::min(files.staged.size(), kMaxListedFiles) +
                              std::min(files.modified.size(), kMaxListedFiles) +
                              std::min(files.untracked.size(), kMaxListedFiles);
    if (shown < total) {
        text.append("    ").append(kGray).append("... and ").append(std::to_string(total - shown));
        text.append(" more").append(kReset).append("\n");
    }
}

[[nodiscard]] CommonExpected<int> run_guarded(std::span<const std::string> arguments,
                                              std::string_view configured_root,
                                              const Console& console) {
    const Options options = parse_options(arguments);

    const std::string_view root_text = common::trim(configured_root);
    if (root_text.empty()) {
        console.err("Error: Workspace root is required. Set LUDIARS_BASE.\n");
        return 1;
    }
    const CommonExpected<std::filesystem::path> root = resolve_directory(root_text);
    if (!root) {
        console.err("Error: cannot resolve the workspace root\n");
        return 1;
    }

    const CommonExpected<std::vector<RepositoryStatus>> repositories = collect_repositories(*root);
    if (!repositories) {
        if (repositories.error().code != CommonError::FileReadFailed)
            return common::Unexpected(repositories.error());
        console.err("Error: cannot read the workspace root: " + display(*root) + "\n");
        return 1;
    }

    if (options.json) {
        const CommonExpected<std::string> json = render_json(*repositories);
        if (!json) return common::Unexpected(json.error());
        console.out(*json);
        return 0;
    }
    console.out(render_text(*repositories, options));
    return 0;
}

} // namespace

Options parse_options(std::span<const std::string> arguments) noexcept {
    Options options;
    for (const std::string& argument : arguments) {
        if (argument == "--all") options.show_all = true;
        if (argument == "-v" || argument == "--verbose") options.verbose = true;
        if (argument == "--json") options.json = true;
    }
    return options;
}

ChangedFiles parse_porcelain_status(std::string_view output) {
    ChangedFiles files;
    std::size_t begin = 0;
    while (begin < output.size()) {
        std::size_t end = output.find('\n', begin);
        if (end == std::string_view::npos) end = output.size();
        const std::string_view line = output.substr(begin, end - begin);
        begin = end + 1;
        if (line.empty()) continue;

        // git の行は `XY <path>` で、先頭の 3 文字は ASCII。
        const char index = line[0];
        const char work = line.size() > 1 ? line[1] : '\0';
        const std::string_view path = line.size() > 3 ? line.substr(3) : std::string_view{};
        if (index != ' ' && index != '?') files.staged.emplace_back(path);
        if (work == 'M' || work == 'D') files.modified.emplace_back(path);
        if (index == '?') files.untracked.emplace_back(path);
    }
    return files;
}

AheadBehind parse_ahead_behind(std::string_view output) {
    const std::string_view trimmed = common::trim(output);
    if (trimmed.empty()) return {};
    const std::vector<std::string_view> parts = split_whitespace(trimmed);
    if (parts.size() != 2) return {};
    return AheadBehind{.ahead = count_or_zero(parts[1]), .behind = count_or_zero(parts[0])};
}

RepositoryStatus analyze_repository(const std::filesystem::path& directory) {
    const std::string directory_utf8 = common::path_to_utf8(directory);
    RepositoryStatus status;
    status.name = display(directory.filename());

    const std::array<std::string, 2> branch_arguments = {"branch", "--show-current"};
    status.branch = std::string(common::trim(git_output(directory_utf8, branch_arguments)));
    if (status.branch.empty()) status.branch = "(detached)";

    // Node 版は出力の全体を trim してから行に分けるので、1 行目が空白で始まる (` M file` など)
    // と、その行だけ 1 文字ずれて読んでいた。ここでは trim せずに読む。
    const std::array<std::string, 2> status_arguments = {"status", "--porcelain"};
    status.files = parse_porcelain_status(git_output(directory_utf8, status_arguments));

    const std::array<std::string, 3> upstream_arguments = {"rev-parse", "--abbrev-ref", "@{u}"};
    const std::string upstream(common::trim(git_output(directory_utf8, upstream_arguments)));
    if (!upstream.empty()) {
        const std::array<std::string, 4> count_arguments = {"rev-list", "--left-right", "--count",
                                                            upstream + "...HEAD"};
        status.tracking = parse_ahead_behind(git_output(directory_utf8, count_arguments));
    }
    return status;
}

common::CommonExpected<std::vector<RepositoryStatus>> collect_repositories(
    const std::filesystem::path& workspace_root) noexcept {
    return common::guard_boundary(
        CommonError::Internal, [&]() -> CommonExpected<std::vector<RepositoryStatus>> {
            std::vector<std::filesystem::path> children;
            std::error_code error;
            std::filesystem::directory_iterator iterator(workspace_root, error);
            const std::filesystem::directory_iterator end;
            while (!error && iterator != end) {
                children.push_back(iterator->path());
                iterator.increment(error);
            }
            if (error)
                return common::make_failure(CommonError::FileReadFailed,
                                            "Cannot read the workspace root.");
            // 実行環境によらず同じ順にする (下の並べ替えで順位が同じになる名前のため)。
            std::ranges::sort(children);

            std::vector<RepositoryStatus> repositories;
            for (const std::filesystem::path& child : children) {
                // シンボリックリンクは辿る (Node 版の statSync と existsSync と同じ)。
                std::error_code probe_error;
                if (!std::filesystem::is_directory(child, probe_error)) continue;
                if (!std::filesystem::exists(child / ".git", probe_error)) continue;
                repositories.push_back(analyze_repository(child));
            }
            std::ranges::stable_sort(
                repositories, [](const RepositoryStatus& left, const RepositoryStatus& right) {
                    if (left.clean() != right.clean()) return !left.clean();
                    return common::locale_compare(left.name, right.name) < 0;
                });
            return repositories;
        });
}

common::CommonExpected<std::string> render_json(
    std::span<const RepositoryStatus> repositories) noexcept {
    return common::guard_boundary(CommonError::Internal, [&]() -> CommonExpected<std::string> {
        Json list = Json::array();
        for (const RepositoryStatus& repository : repositories) {
            Json files = Json::object();
            files["modified"] = repository.files.modified;
            files["untracked"] = repository.files.untracked;
            files["staged"] = repository.files.staged;

            Json entry = Json::object();
            entry["name"] = repository.name;
            entry["branch"] = repository.branch;
            entry["modified"] = repository.files.modified.size();
            entry["untracked"] = repository.files.untracked.size();
            entry["staged"] = repository.files.staged.size();
            entry["ahead"] = repository.tracking.ahead;
            entry["behind"] = repository.tracking.behind;
            entry["clean"] = repository.clean();
            entry["files"] = std::move(files);
            list.push_back(std::move(entry));
        }
        CommonExpected<std::string> text = common::serialize_json(list);
        if (!text) return text;
        text->append("\n");
        return text;
    });
}

std::string render_text(std::span<const RepositoryStatus> repositories, const Options& options) {
    const auto dirty_count = static_cast<std::size_t>(std::ranges::count_if(
        repositories, [](const RepositoryStatus& repository) { return !repository.clean(); }));

    std::string text = "\n  LUDIARS Repo Status \xE2\x80\x94 "; // U+2014 —
    text.append(std::to_string(repositories.size())).append(" repos, ");
    text.append(std::to_string(dirty_count)).append(" dirty, ");
    text.append(std::to_string(repositories.size() - dirty_count)).append(" clean\n\n");

    if ((options.show_all ? repositories.size() : dirty_count) == 0) {
        text.append("  All repositories are clean.\n\n");
        return text;
    }
    for (const RepositoryStatus& repository : repositories) {
        if (!options.show_all && repository.clean()) continue;
        append_repository(text, repository, options.verbose);
    }
    text.append("\n");
    return text;
}

common::CommonExpected<int> run(std::span<const std::string> arguments,
                                std::string_view configured_root, const Console& console) noexcept {
    AIFORMAT_EXPECTS(static_cast<bool>(console.out));
    AIFORMAT_EXPECTS(static_cast<bool>(console.err));
    return common::guard_boundary(CommonError::Internal, [&]() -> CommonExpected<int> {
        return run_guarded(arguments, configured_root, console);
    });
}

} // namespace aiformat::repo_status
