#include "aiformat/leak_scan/cli.h"

#include "aiformat/common/atomic_write_file.h"
#include "aiformat/common/boundary.h"
#include "aiformat/common/environment.h"
#include "aiformat/common/json.h"
#include "aiformat/common/path_utf8.h"
#include "aiformat/leak/category_policy.h"
#include "aiformat/leak/host_identifiers.h"
#include "aiformat/leak/scanner.h"
#include "aiformat/leak_cli/paths.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <system_error>
#include <utility>
#include <vector>

namespace aiformat::leak_scan {

namespace {

using common::CommonError;
using common::CommonExpected;
using common::Json;
using common::Unexpected;
using leak_cli::Console;

constexpr std::string_view kProgramName = "aiformat-leak-scan";
constexpr std::string_view kShortUsage = "Usage: aiformat-leak-scan <scan|list|add|remove> [args]";
constexpr std::string_view kUsage =
    "Usage: aiformat-leak-scan <scan|list|add|remove> [args]\n"
    "  --config <path>   Read/write an ignored or external keyword file\n"
    "  --show-content    Explicitly include matching source lines\n"
    "  -v, --verbose     Show scan targets and timing";

// 失敗の文言 (標準エラーにそのまま出す)。登録語の値を入れない。
// Node 版が文言を決めている失敗 (--config の値が無い)
// はその文言のまま、ほかはプログラム名を前に付ける。
[[nodiscard]] Unexpected<common::CommonFailure> fail_verbatim(std::string message) {
    return common::make_failure(CommonError::InvalidArgument, std::move(message));
}

[[nodiscard]] Unexpected<common::CommonFailure> fail(std::string_view message) {
    std::string text(kProgramName);
    text.append(": ").append(message);
    return fail_verbatim(std::move(text));
}

[[nodiscard]] bool contains(std::span<const std::string> values, std::string_view value) {
    return std::ranges::find(values, value) != values.end();
}

[[nodiscard]] std::string join(std::span<const std::string> parts, std::string_view separator) {
    std::string joined;
    for (std::size_t index = 0; index < parts.size(); ++index) {
        if (index > 0) joined.append(separator);
        joined.append(parts[index]);
    }
    return joined;
}

struct Invocation {
    bool verbose = false;
    bool show_content = false;
    std::string config_path{};
    // フラグと --config の値を除いた残り。先頭がコマンド。
    std::vector<std::string> arguments{};
};

struct ScanSettings {
    bool verbose = false;
    bool show_content = false;
};

// Node 版の入口と同じ規則で引数を分ける。フラグは位置によらず効き、--config は最初の 1
// つの値を使う。
[[nodiscard]] CommonExpected<Invocation> parse_invocation(std::span<const std::string> raw,
                                                          const Environment& environment) {
    Invocation invocation;
    invocation.verbose = contains(raw, "-v") || contains(raw, "--verbose");
    invocation.show_content = contains(raw, "--show-content");

    const auto config_option = std::ranges::find(raw, std::string_view{"--config"});
    const auto config_value = config_option == raw.end() ? raw.end() : std::next(config_option);
    if (config_option != raw.end()) {
        if (config_value == raw.end() || config_value->empty() || config_value->starts_with("--"))
            return fail_verbatim("--config requires a path.");
        CommonExpected<std::string> resolved = leak_cli::resolve_path(*config_value);
        if (!resolved) return fail("Cannot resolve the --config path.");
        invocation.config_path = std::move(*resolved);
    } else if (environment.default_config_path) {
        invocation.config_path = *environment.default_config_path;
    } else {
        return fail("Cannot locate the default keyword file. Pass --config <path>.");
    }

    for (auto argument = raw.begin(); argument != raw.end(); ++argument) {
        if (*argument == "-v" || *argument == "--verbose" || *argument == "--show-content" ||
            *argument == "--config" || argument == config_value) {
            continue;
        }
        invocation.arguments.push_back(*argument);
    }
    return invocation;
}

// GUI (serve と --port) は C++ 版に無い。黙って無視せず、無いことが分かる失敗にする。
// add / remove の後ろの語は登録語の一部なので、そこでは --port を引数として扱わない。
[[nodiscard]] CommonExpected<void> reject_gui_arguments(std::span<const std::string> arguments) {
    if (arguments.empty()) return {};
    const std::string& command = arguments.front();
    if (command == "serve") {
        return fail(
            "the 'serve' GUI mode is not available in the C++ version. "
            "Use scripts/env-leak-checker.mjs serve.");
    }
    if (command != "add" && command != "remove" && contains(arguments, "--port")) {
        return fail(
            "--port belongs to the 'serve' GUI mode, which is not available in the C++ "
            "version.");
    }
    return {};
}

// 語ファイルが無ければ空の設定 (Node 版の loadKeywords と同じ)。
[[nodiscard]] CommonExpected<leak::KeywordConfig> load_keywords(std::string_view config_path) {
    if (!leak_cli::path_exists(config_path)) return leak::KeywordConfig{};
    leak::LeakExpected<leak::KeywordConfig> config = leak::load_keyword_config(config_path);
    if (!config) return fail(config.error().message);
    return std::move(*config);
}

[[nodiscard]] CommonExpected<void> save_keywords(std::string_view config_path,
                                                 const leak::KeywordConfig& config) {
    const CommonExpected<std::string> serialized = serialize_keyword_config(config);
    if (!serialized) return fail("Cannot serialize the keyword configuration.");
    const CommonExpected<void> written =
        common::atomic_write_file(common::path_from_utf8(config_path), *serialized);
    if (!written) return fail("Cannot write the keyword configuration.");
    return {};
}

[[nodiscard]] Json keyword_to_json(const leak::Keyword& keyword) {
    if (keyword.id == keyword.value && keyword.match == leak::KeywordMatch::Substring &&
        !keyword.category) {
        return keyword.value;
    }
    Json json = Json::object();
    json["id"] = keyword.id;
    json["value"] = keyword.value;
    json["match"] = std::string(leak::to_string(keyword.match));
    if (keyword.category) json["category"] = std::string(leak::to_string(*keyword.category));
    return json;
}

[[nodiscard]] Json keyword_config_to_json(const leak::KeywordConfig& config) {
    Json keywords = Json::array();
    for (const leak::Keyword& keyword : config.keywords)
        keywords.push_back(keyword_to_json(keyword));
    Json ignore_patterns = Json::array();
    for (const std::string& pattern : config.ignore_patterns) ignore_patterns.push_back(pattern);

    Json json = Json::object();
    json["keywords"] = std::move(keywords);
    json["ignore_patterns"] = std::move(ignore_patterns);

    // 既定 (advisory) と違う扱いだけを書き戻す。add / remove で categories が消えないように。
    Json categories = Json::object();
    const auto add_category = [&](leak::FindingKind kind) {
        const std::optional<leak::CategoryMode> mode = leak::category_mode(config.categories, kind);
        if (mode && *mode != leak::CategoryMode::Advisory)
            categories[std::string(leak::to_string(kind))] = std::string(leak::to_string(*mode));
    };
    std::ranges::for_each(leak::kBuiltinDetectorKinds, add_category);
    std::ranges::for_each(leak::kKeywordCategoryKinds, add_category);
    if (!categories.empty()) json["categories"] = std::move(categories);

    if (!config.workspace_roots.empty()) {
        Json roots = Json::array();
        for (const std::string& root : config.workspace_roots) roots.push_back(root);
        json["workspaceRoots"] = std::move(roots);
    }
    return json;
}

[[nodiscard]] std::vector<std::string> keyword_ids(std::span<const leak::Keyword> keywords) {
    std::vector<std::string> ids;
    ids.reserve(keywords.size());
    for (const leak::Keyword& keyword : keywords) ids.push_back(keyword.id);
    return ids;
}

// advisory の種類 (既定) は件数を出すだけで、終了コードを 1 にしない。
[[nodiscard]] std::string format_kind_counts(std::span<const leak::Finding> hits) {
    const leak::KindCounts counts = leak::count_by_kind(hits);
    if (counts.empty()) return {};
    std::string text = " [";
    for (std::size_t index = 0; index < counts.size(); ++index) {
        if (index > 0) text.append(", ");
        text.append(leak::to_string(counts[index].first))
            .append("=")
            .append(std::to_string(counts[index].second));
    }
    text.append("]");
    return text;
}

void print_hits(const Console& console, std::string_view repository_name,
                std::span<const leak::Finding> hits) {
    if (hits.empty()) return;
    std::string header = "\n=== ";
    header.append(repository_name)
        .append(" (")
        .append(std::to_string(hits.size()))
        .append(" hits) ===");
    console.print(header);
    for (const leak::Finding& hit : hits) {
        std::string line = "  ";
        line.append(hit.file).append(":").append(std::to_string(hit.line)).append("  ");
        for (std::size_t index = 0; index < hit.keyword_ids.size(); ++index) {
            if (index > 0) line.append(" ");
            line.append("[").append(hit.keyword_ids[index]).append("]");
        }
        console.print(line);
        // content は --show-content を付けたときだけある。空の行は出さない (Node 版と同じ)。
        if (hit.content && !hit.content->empty()) console.print("    " + *hit.content);
    }
}

void log_verbose(const Console& console, const ScanSettings& settings, std::string_view text) {
    if (settings.verbose) console.print("[v] " + std::string(text));
}

[[nodiscard]] CommonExpected<std::vector<leak::Finding>> scan_repository(
    std::string_view repository_path, const leak::KeywordConfig& config,
    const ScanSettings& settings, const Console& console) {
    const std::vector<leak::Keyword> keywords =
        leak::active_keywords(config.keywords, config.categories);
    const std::vector<leak::Detector> detectors = leak::active_detectors(config.categories);
    if (keywords.empty() && detectors.empty()) return std::vector<leak::Finding>{};

    const std::string repository_name(leak_cli::base_name(repository_path));
    log_verbose(console, settings,
                "Scanning: " + repository_name + " (" + std::string(repository_path) + ")");
    log_verbose(console, settings, "  keyword labels: " + join(keyword_ids(keywords), ", "));
    std::vector<std::string> detector_ids;
    for (const leak::Detector& detector : detectors) detector_ids.push_back(detector.id);
    log_verbose(console, settings, "  detectors: " + join(detector_ids, ", "));

    const auto started = std::chrono::steady_clock::now();
    leak::LeakExpected<std::vector<leak::Finding>> results = leak::scan_directory(
        repository_path, keywords,
        leak::ScanDirectoryConfig{
            .ignore_patterns = config.ignore_patterns,
            .include_content = settings.show_content,
            .ignore_nested_repositories = false,
            .relative_files = std::nullopt,
            .strict = false,
            .detectors = detectors,
            .exclusions = leak::ScanExclusions{.workspace_roots = config.workspace_roots}});
    if (!results) return fail(results.error().message);
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - started);
    log_verbose(console, settings,
                "  " + repository_name + ": " + std::to_string(results->size()) + " hit(s) in " +
                    std::to_string(elapsed.count()) + "ms");
    return std::move(*results);
}

struct LocalRepository {
    std::string name{};
    std::string path{};
};

// directory の直下にある、`.git` を持つディレクトリ。名前のバイト列の昇順に並べる
// (Node 版は OS が返す順)。
[[nodiscard]] CommonExpected<std::vector<LocalRepository>> list_repositories(
    std::string_view directory) {
    std::vector<LocalRepository> repositories;
    std::error_code error;
    std::filesystem::directory_iterator iterator(common::path_from_utf8(directory), error);
    const std::filesystem::directory_iterator end;
    while (!error && iterator != end) {
        std::error_code probe_error;
        // シンボリックリンクは辿る (Node 版の statSync と同じ)。調べられないものは飛ばす。
        if (std::filesystem::is_directory(iterator->path(), probe_error) &&
            std::filesystem::exists(iterator->path() / ".git", probe_error)) {
            repositories.push_back(
                LocalRepository{.name = common::path_to_utf8(iterator->path().filename()),
                                .path = common::path_to_utf8(iterator->path())});
        }
        iterator.increment(error);
    }
    if (error) return fail("Cannot read the target directory.");
    std::ranges::sort(repositories, {}, &LocalRepository::name);
    return repositories;
}

[[nodiscard]] int exit_code_for(std::span<const leak::Finding> hits,
                                const leak::KeywordConfig& config, std::size_t& gating_count) {
    gating_count = leak::partition_findings(hits, config.categories).enforced.size();
    return gating_count > 0 ? kExitFindings : kExitClean;
}

[[nodiscard]] CommonExpected<int> scan_single_repository(std::string_view target,
                                                         const leak::KeywordConfig& config,
                                                         const ScanSettings& settings,
                                                         const Console& console) {
    console.print("Target: " + std::string(target));
    const CommonExpected<std::vector<leak::Finding>> hits =
        scan_repository(target, config, settings, console);
    if (!hits) return Unexpected(hits.error());
    print_hits(console, leak_cli::base_name(target), *hits);
    std::size_t gating_count = 0;
    const int exit_code = exit_code_for(*hits, config, gating_count);
    console.print("\nTotal: " + std::to_string(hits->size()) + " hit(s), " +
                  std::to_string(gating_count) + " gating" + format_kind_counts(*hits));
    return exit_code;
}

[[nodiscard]] CommonExpected<int> scan_workspace(std::string_view target,
                                                 const leak::KeywordConfig& config,
                                                 const ScanSettings& settings,
                                                 const Console& console) {
    const CommonExpected<std::vector<LocalRepository>> repositories = list_repositories(target);
    if (!repositories) return Unexpected(repositories.error());
    console.print("Target: " + std::to_string(repositories->size()) + " repositories in " +
                  std::string(target));
    std::vector<std::string> names;
    for (const LocalRepository& repository : *repositories) names.push_back(repository.name);
    log_verbose(console, settings, "Repos: " + join(names, ", "));

    std::vector<leak::Finding> all_hits;
    std::size_t clean = 0;
    for (const LocalRepository& repository : *repositories) {
        CommonExpected<std::vector<leak::Finding>> hits =
            scan_repository(repository.path, config, settings, console);
        if (!hits) return Unexpected(std::move(hits).error());
        if (hits->empty()) {
            ++clean;
            continue;
        }
        print_hits(console, repository.name, *hits);
        std::ranges::move(*hits, std::back_inserter(all_hits));
    }
    std::size_t gating_count = 0;
    const int exit_code = exit_code_for(all_hits, config, gating_count);
    console.print("\nTotal: " + std::to_string(all_hits.size()) + " hit(s), " +
                  std::to_string(gating_count) + " gating across " +
                  std::to_string(repositories->size()) + " repositories (" + std::to_string(clean) +
                  " clean)" + format_kind_counts(all_hits));
    return exit_code;
}

[[nodiscard]] CommonExpected<int> run_scan(std::span<const std::string> arguments,
                                           const leak::KeywordConfig& config,
                                           const ScanSettings& settings,
                                           const Environment& environment, const Console& console) {
    // 走査する場所は、引数があればそれ、無ければ LUDIARS_BASE。機材に固有の既定の場所は持たない。
    const bool has_target = arguments.size() > 1 && !arguments[1].empty();
    const bool has_base = environment.base_directory && !environment.base_directory->empty();
    if (!has_target && !has_base)
        return fail("LUDIARS_BASE is required when no repository path is supplied.");
    CommonExpected<std::string> target =
        leak_cli::resolve_path(has_target ? arguments[1] : *environment.base_directory);
    if (!target) return fail("Cannot resolve the scan target path.");

    if (config.keywords.empty()) {
        console.print("No keywords registered. Use 'add' to register.");
        return kExitClean;
    }
    console.print("Keyword labels: " + join(keyword_ids(config.keywords), ", "));

    if (leak_cli::path_exists(leak_cli::join_path(*target, ".git")))
        return scan_single_repository(*target, config, settings, console);
    return scan_workspace(*target, config, settings, console);
}

[[nodiscard]] int run_list(const leak::KeywordConfig& config, const Console& console) {
    // Node 版の console.log("Keywords:", "") と同じく、語があるときは末尾に空白が 1 つ付く。
    console.print(config.keywords.empty() ? "Keywords: (none)" : "Keywords: ");
    for (const leak::Keyword& keyword : config.keywords) console.print("  - " + keyword.id);
    return kExitClean;
}

// add / remove は、引数に書かれた語を確認のためにそのまま返す (Node 版と同じ)。
[[nodiscard]] CommonExpected<int> run_add(std::span<const std::string> arguments,
                                          std::string_view config_path, leak::KeywordConfig config,
                                          const Console& console) {
    const std::string value = join(arguments.subspan(1), " ");
    if (value.empty()) {
        console.print_error("Usage: add <keyword>");
        return kExitFindings;
    }
    if (std::ranges::find(config.keywords, value, &leak::Keyword::value) != config.keywords.end()) {
        console.print("Already exists: \"" + value + "\"");
        return kExitClean;
    }
    config.keywords.push_back(leak::Keyword{
        .id = value, .value = value, .match = leak::KeywordMatch::Substring, .category = {}});
    const CommonExpected<void> saved = save_keywords(config_path, config);
    if (!saved) return Unexpected(saved.error());
    console.print("Added: \"" + value + "\"");
    return kExitClean;
}

[[nodiscard]] CommonExpected<int> run_remove(std::span<const std::string> arguments,
                                             std::string_view config_path,
                                             leak::KeywordConfig config, const Console& console) {
    const std::string value = join(arguments.subspan(1), " ");
    const auto found = std::ranges::find(config.keywords, value, &leak::Keyword::value);
    if (found == config.keywords.end()) {
        console.print("Not found: \"" + value + "\"");
        return kExitClean;
    }
    config.keywords.erase(found);
    const CommonExpected<void> saved = save_keywords(config_path, config);
    if (!saved) return Unexpected(saved.error());
    console.print("Removed: \"" + value + "\"");
    return kExitClean;
}

[[nodiscard]] CommonExpected<int> run_checked(std::span<const std::string> raw_arguments,
                                              const Environment& environment,
                                              const Console& console) {
    CommonExpected<Invocation> invocation = parse_invocation(raw_arguments, environment);
    if (!invocation) return Unexpected(std::move(invocation).error());
    const std::span<const std::string> arguments = invocation->arguments;
    const CommonExpected<void> gui_checked = reject_gui_arguments(arguments);
    if (!gui_checked) return Unexpected(gui_checked.error());
    if (arguments.empty()) {
        console.print(kUsage);
        return kExitClean;
    }

    // Node 版と同じく、どのコマンドでも先に語ファイルを読む (壊れていれば、ここで失敗する)。
    CommonExpected<leak::KeywordConfig> config = load_keywords(invocation->config_path);
    if (!config) return Unexpected(std::move(config).error());

    const std::string& command = arguments.front();
    if (command == "list") return run_list(*config, console);
    if (command == "add")
        return run_add(arguments, invocation->config_path, std::move(*config), console);
    if (command == "remove")
        return run_remove(arguments, invocation->config_path, std::move(*config), console);
    if (command == "scan") {
        return run_scan(
            arguments, *config,
            ScanSettings{.verbose = invocation->verbose, .show_content = invocation->show_content},
            environment, console);
    }
    console.print(kShortUsage);
    return kExitFailure;
}

} // namespace

Environment process_environment() {
    Environment environment;
    environment.base_directory = common::environment_variable("LUDIARS_BASE");
    const CommonExpected<std::string> directory = leak_cli::executable_directory();
    if (directory)
        environment.default_config_path = leak_cli::join_path(*directory, kDefaultConfigFileName);
    return environment;
}

int run(std::span<const std::string> arguments, const Environment& environment,
        const Console& console) noexcept {
    const CommonExpected<int> exit_code = common::guard_boundary(
        CommonError::Internal, [&] { return run_checked(arguments, environment, console); });
    if (exit_code) return *exit_code;
    // 失敗の文言を出す。出すこと自体に失敗しても、終了コードは失敗のまま返す。
    static_cast<void>(common::guard_boundary(CommonError::Internal, [&]() -> CommonExpected<void> {
        console.print_error(exit_code.error().message);
        return {};
    }));
    return kExitFailure;
}

CommonExpected<std::string> serialize_keyword_config(const leak::KeywordConfig& config) noexcept {
    return common::guard_boundary(CommonError::Internal, [&]() -> CommonExpected<std::string> {
        CommonExpected<std::string> serialized =
            common::serialize_json(keyword_config_to_json(config));
        if (!serialized) return Unexpected(std::move(serialized).error());
        serialized->push_back('\n');
        return serialized;
    });
}

} // namespace aiformat::leak_scan
