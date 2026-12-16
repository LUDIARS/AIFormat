#include "aiformat/leak/leak_exclusions.h"

#include "aiformat/common/text.h"

#include <algorithm>
#include <array>
#include <cstddef>

// 元の正規表現はどれも ASCII の範囲だけを見るので、ASCII
// の小文字にそろえたパスに対して手で照合する。

namespace aiformat::leak {

namespace {

// 区切りを `/` にそろえ、ASCII の英字を小文字にする (元の式の i フラグに当たる)。
[[nodiscard]] std::string normalize_repo_path(std::string_view path) {
    std::string normalized = common::to_ascii_lower(path);
    std::ranges::replace(normalized, '\\', '/');
    return normalized;
}

// `(^|/)<directory>/` が path にあるか。
[[nodiscard]] bool has_directory(std::string_view path, std::string_view directory) noexcept {
    std::size_t position = path.find(directory);
    while (position != std::string_view::npos) {
        const std::size_t end = position + directory.size();
        const bool starts_segment = position == 0 || path[position - 1] == '/';
        if (starts_segment && end < path.size() && path[end] == '/') return true;
        position = path.find(directory, position + 1);
    }
    return false;
}

[[nodiscard]] bool is_ascii_alphanumeric(char character) noexcept {
    return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
           (character >= '0' && character <= '9');
}

// TEST_FILE: \.(test|spec)\.[a-z0-9]+$  (path は小文字にそろえてある)
[[nodiscard]] bool has_test_suffix(std::string_view path) noexcept {
    std::size_t extension_begin = path.size();
    while (extension_begin > 0 && is_ascii_alphanumeric(path[extension_begin - 1]))
        --extension_begin;
    if (extension_begin == path.size() || extension_begin == 0 || path[extension_begin - 1] != '.')
        return false;
    const std::string_view stem = path.substr(0, extension_begin - 1);
    return stem.ends_with(".test") || stem.ends_with(".spec");
}

[[nodiscard]] bool is_host_finding_kind(FindingKind kind) noexcept {
    return kind != FindingKind::Keyword;
}

} // namespace

// GENERATED_REPORT_PATH: (^|\/)report\/|\.html?$|\.html\.json$  (i フラグ)
bool is_generated_report_path(std::string_view path) {
    const std::string normalized = normalize_repo_path(path);
    return has_directory(normalized, "report") || normalized.ends_with(".html") ||
           normalized.ends_with(".htm") || normalized.ends_with(".html.json");
}

// TEST_PATH: (^|\/)(tests?|__tests__|fixtures?)\/  (i フラグ)、または TEST_FILE
bool is_test_path(std::string_view path) {
    const std::string normalized = normalize_repo_path(path);
    constexpr std::array<std::string_view, 5> kTestDirectories = {"test", "tests", "__tests__",
                                                                  "fixture", "fixtures"};
    const bool in_test_directory = std::ranges::any_of(
        kTestDirectories,
        [&](std::string_view directory) { return has_directory(normalized, directory); });
    return in_test_directory || has_test_suffix(normalized);
}

bool is_excluded_host_finding(const HostFindingView& finding,
                              std::span<const std::string> workspace_roots) {
    if (!finding.kind || !is_host_finding_kind(*finding.kind)) return false;
    if (is_generated_report_path(finding.path) || is_test_path(finding.path)) return true;
    return *finding.kind == FindingKind::LocalPath &&
           local_paths_all_under_roots(finding.line_text, workspace_roots);
}

} // namespace aiformat::leak
