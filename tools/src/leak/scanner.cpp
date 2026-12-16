#include "aiformat/leak/scanner.h"

#include "aiformat/common/boundary.h"
#include "aiformat/common/file_io.h"
#include "aiformat/common/path_utf8.h"
#include "aiformat/common/text.h"
#include "aiformat/leak/leak_exclusions.h"
#include "scan_paths.h"
#include "text_match.h"

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <system_error>
#include <utility>

namespace aiformat::leak {

namespace {

using common::Unexpected;

constexpr std::size_t kMaxContentUnits = 200;

struct ScanTarget {
    std::filesystem::path full_path;
    std::string relative_path; // 区切りは `/`
};

[[nodiscard]] Unexpected<LeakFailure> scan_failed(std::string message) {
    return make_failure(LeakError::ScanFailed, std::move(message));
}

[[nodiscard]] std::string with_forward_slashes(std::string_view path) {
    std::string normalized(path);
    std::ranges::replace(normalized, '\\', '/');
    return normalized;
}

void add_unique(std::vector<FindingKind>& kinds, FindingKind kind) {
    if (std::ranges::find(kinds, kind) == kinds.end()) kinds.push_back(kind);
}

struct DirectoryEntry {
    std::string name;
    std::filesystem::path path;
    std::filesystem::file_type type = std::filesystem::file_type::unknown;
};

// 1 つのディレクトリの中身を、名前のバイト列の昇順で返す (結果を実行環境によらず同じ順にするため)。
[[nodiscard]] LeakExpected<std::vector<DirectoryEntry>> read_directory(
    const std::filesystem::path& directory, bool strict) {
    std::vector<DirectoryEntry> entries;
    std::error_code error;
    std::filesystem::directory_iterator iterator(directory, error);
    const std::filesystem::directory_iterator end;
    while (!error && iterator != end) {
        std::error_code status_error;
        const std::filesystem::file_status status = iterator->symlink_status(status_error);
        entries.push_back(DirectoryEntry{
            .name = common::to_well_formed_utf8(common::path_to_utf8(iterator->path().filename())),
            .path = iterator->path(),
            .type = status_error ? std::filesystem::file_type::unknown : status.type()});
        iterator.increment(error);
    }
    if (error) {
        if (strict) return scan_failed("Cannot read a directory to scan.");
        // strict でなければ、読めないディレクトリは無かったものとして扱う
        // (途中まで読めた分も捨てる)。
        return std::vector<DirectoryEntry>{};
    }
    std::ranges::sort(entries, {}, &DirectoryEntry::name);
    return entries;
}

[[nodiscard]] bool has_git_entry(const std::filesystem::path& directory) {
    std::error_code error;
    return std::filesystem::exists(directory / ".git", error);
}

// ディレクトリを辿って、走査するファイルを targets に集める。シンボリックリンクは辿らない。
[[nodiscard]] LeakExpected<void> walk_directory(const std::filesystem::path& directory,
                                                const std::string& relative_base,
                                                const PathFilter& filter,
                                                const ScanDirectoryConfig& config,
                                                std::vector<ScanTarget>& targets) {
    LeakExpected<std::vector<DirectoryEntry>> entries = read_directory(directory, config.strict);
    if (!entries) return Unexpected(std::move(entries).error());

    for (const DirectoryEntry& entry : *entries) {
        if (entry.type == std::filesystem::file_type::symlink) continue;
        const bool is_directory = entry.type == std::filesystem::file_type::directory;
        if (is_directory && detail::is_ignored_directory(entry.name)) continue;

        const std::string relative_path =
            relative_base.empty() ? entry.name : relative_base + "/" + entry.name;
        if (filter.matches_ignore_pattern(relative_path)) continue;

        if (is_directory) {
            if (config.ignore_nested_repositories && has_git_entry(entry.path)) continue;
            LeakExpected<void> walked =
                walk_directory(entry.path, relative_path, filter, config, targets);
            if (!walked) return walked;
        } else if (entry.type == std::filesystem::file_type::regular &&
                   !detail::should_ignore_file(relative_path)) {
            targets.push_back(ScanTarget{.full_path = entry.path, .relative_path = relative_path});
        }
    }
    return {};
}

// 走査するテキストを読む。対象でないファイル (無い、通常のファイルでない、NUL を含む) は nullopt。
[[nodiscard]] LeakExpected<std::optional<std::string>> read_text_file(
    const std::filesystem::path& path, bool strict) {
    using Result = LeakExpected<std::optional<std::string>>;
    std::error_code error;
    const std::filesystem::file_status status = std::filesystem::symlink_status(path, error);
    if (status.type() == std::filesystem::file_type::not_found) return Result{std::nullopt};
    if (error) {
        if (strict) return scan_failed("Cannot read a file to scan.");
        return Result{std::nullopt};
    }
    if (status.type() != std::filesystem::file_type::regular) return Result{std::nullopt};

    common::CommonExpected<std::string> bytes = common::read_file(path);
    if (!bytes) {
        // 調べてから読むまでの間に消えたファイルは、無いものとして扱う。
        if (bytes.error().code == common::CommonError::FileNotFound || !strict)
            return Result{std::nullopt};
        return scan_failed("Cannot read a file to scan.");
    }
    if (bytes->find('\0') != std::string::npos) return Result{std::nullopt};
    return Result{common::to_well_formed_utf8(*bytes)};
}

[[nodiscard]] std::vector<ScanTarget> tracked_targets(const std::filesystem::path& root,
                                                      const PathFilter& filter,
                                                      std::span<const std::string> relative_files) {
    std::vector<ScanTarget> targets;
    for (const std::string& raw : relative_files) {
        std::string relative_path = with_forward_slashes(raw);
        if (filter.should_ignore(relative_path)) continue;
        std::filesystem::path full_path = root / common::path_from_utf8(relative_path);
        targets.push_back(ScanTarget{.full_path = std::move(full_path),
                                     .relative_path = std::move(relative_path)});
    }
    return targets;
}

} // namespace

TextScanner::TextScanner(std::vector<Keyword> keywords, std::vector<SearchableKeyword> searchable,
                         TextScannerConfig config)
    : keywords_(std::move(keywords)),
      searchable_(std::move(searchable)),
      config_(std::move(config)) {}

LeakExpected<TextScanner> TextScanner::create(std::span<const Keyword> keywords,
                                              TextScannerConfig config) noexcept {
    return common::guard_boundary(LeakError::Internal, [&]() -> LeakExpected<TextScanner> {
        LeakExpected<std::vector<Keyword>> normalized = normalize_keywords(keywords);
        if (!normalized) return Unexpected(std::move(normalized).error());
        std::vector<SearchableKeyword> searchable;
        searchable.reserve(normalized->size());
        for (const Keyword& keyword : *normalized) {
            searchable.push_back(SearchableKeyword{
                .keyword = keyword, .lowercase_value = common::to_lower(keyword.value)});
        }
        return TextScanner(std::move(*normalized), std::move(searchable), std::move(config));
    });
}

// 種類つきの所見は、生成レポート・テスト・ワークスペースルート配下だけの行を数えない
// (leak_exclusions.h)。 従来の語 (category 無し) は除外しない。
bool TextScanner::is_excluded(std::optional<FindingKind> kind, std::string_view relative_path,
                              std::string_view line) const {
    if (!config_.exclusions) return false;
    return is_excluded_host_finding(
        HostFindingView{.kind = kind, .path = relative_path, .line_text = line},
        config_.exclusions->workspace_roots);
}

LeakExpected<std::vector<Finding>> TextScanner::scan(std::string_view relative_path,
                                                     std::string_view content) const noexcept {
    return common::guard_boundary(LeakError::Internal, [&]() -> LeakExpected<std::vector<Finding>> {
        std::vector<Finding> findings;

        // まずファイル全体で当たる語だけに絞る。大半のファイルはここで終わる。
        const std::string lowercase_content = common::to_lower(content);
        std::vector<const SearchableKeyword*> file_keywords;
        for (const SearchableKeyword& keyword : searchable_) {
            if (detail::includes_keyword(lowercase_content, keyword.lowercase_value,
                                         keyword.keyword.match)) {
                file_keywords.push_back(&keyword);
            }
        }
        if (file_keywords.empty() && config_.detectors.empty()) return findings;

        std::optional<std::string> redacted_file; // 最初の所見で 1 回だけ作る
        const std::vector<std::string_view> lines = common::split_lines(content);
        for (std::size_t index = 0; index < lines.size(); ++index) {
            const std::string_view line = lines[index];
            const std::string lowercase_line = common::to_lower(line);
            Finding finding;
            bool has_kind_other_than_keyword = false;
            for (const SearchableKeyword* keyword : file_keywords) {
                if (!detail::includes_keyword(lowercase_line, keyword->lowercase_value,
                                              keyword->keyword.match))
                    continue;
                if (is_excluded(keyword->keyword.category, relative_path, line)) continue;
                finding.keyword_ids.push_back(keyword->keyword.id);
                add_unique(finding.kinds, keyword->keyword.category.value_or(FindingKind::Keyword));
                has_kind_other_than_keyword =
                    has_kind_other_than_keyword || keyword->keyword.category.has_value();
            }
            for (const Detector& detector : config_.detectors) {
                if (!detector_matches(detector, line) ||
                    is_excluded(detector.kind, relative_path, line))
                    continue;
                finding.keyword_ids.push_back(detector.id);
                add_unique(finding.kinds, detector.kind);
                has_kind_other_than_keyword =
                    has_kind_other_than_keyword || detector.kind != FindingKind::Keyword;
            }
            if (finding.keyword_ids.empty()) continue;

            if (!redacted_file) {
                LeakExpected<std::string> redacted =
                    redact_keyword_values(with_forward_slashes(relative_path), keywords_);
                if (!redacted) return Unexpected(std::move(redacted).error());
                redacted_file = std::move(*redacted);
            }
            finding.file = *redacted_file;
            finding.line = index + 1;
            // 従来の語だけの所見は形を変えない (kinds 無し = keyword)。
            if (!has_kind_other_than_keyword) finding.kinds.clear();
            if (config_.include_content) {
                finding.content =
                    std::string(common::utf16_prefix(common::trim(line), kMaxContentUnits));
            }
            findings.push_back(std::move(finding));
        }
        return findings;
    });
}

LeakExpected<std::vector<Finding>> scan_directory(std::string_view root,
                                                  std::span<const Keyword> keywords,
                                                  const ScanDirectoryConfig& config) noexcept {
    return common::guard_boundary(LeakError::Internal, [&]() -> LeakExpected<std::vector<Finding>> {
        LeakExpected<std::vector<Keyword>> normalized = normalize_keywords(keywords);
        if (!normalized) return Unexpected(std::move(normalized).error());
        std::vector<Finding> findings;
        if (normalized->empty() && config.detectors.empty()) return findings;

        const PathFilter filter = PathFilter::create(config.ignore_patterns);
        LeakExpected<TextScanner> scanner = TextScanner::create(
            *normalized, TextScannerConfig{.include_content = config.include_content,
                                           .detectors = config.detectors,
                                           .exclusions = config.exclusions});
        if (!scanner) return Unexpected(std::move(scanner).error());

        const std::filesystem::path root_path = common::path_from_utf8(root);
        std::vector<ScanTarget> targets;
        if (config.relative_files) {
            targets = tracked_targets(root_path, filter, *config.relative_files);
        } else {
            LeakExpected<void> walked =
                walk_directory(root_path, std::string(), filter, config, targets);
            if (!walked) return Unexpected(std::move(walked).error());
        }

        for (const ScanTarget& target : targets) {
            LeakExpected<std::optional<std::string>> content =
                read_text_file(target.full_path, config.strict);
            if (!content) return Unexpected(std::move(content).error());
            if (!content->has_value()) continue;
            LeakExpected<std::vector<Finding>> file_findings =
                scanner->scan(target.relative_path, **content);
            if (!file_findings) return Unexpected(std::move(file_findings).error());
            std::ranges::move(*file_findings, std::back_inserter(findings));
        }
        return findings;
    });
}

} // namespace aiformat::leak
