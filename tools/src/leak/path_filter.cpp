#include "aiformat/common/text.h"
#include "aiformat/leak/scanner.h"
#include "scan_paths.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace aiformat::leak {

namespace {

constexpr std::array<std::string_view, 16> kIgnoredDirectories = {
    ".git", ".next",   ".nuxt", ".pnpm-store",  ".venv", "__pycache__", "build", "coverage",
    "dist", "Library", "Logs",  "node_modules", "obj",   "target",      "Temp",  "venv",
};

constexpr std::array<std::string_view, 45> kIgnoredExtensions = {
    ".7z",    ".a",   ".avi",  ".bin",  ".blend", ".bmp", ".class", ".db",    ".dll",
    ".dylib", ".eot", ".exe",  ".fbx",  ".gif",   ".gz",  ".ico",   ".jar",   ".jpeg",
    ".jpg",   ".lib", ".lock", ".mov",  ".mp3",   ".mp4", ".o",     ".obj",   ".ogg",
    ".otf",   ".pdf", ".png",  ".psb",  ".psd",   ".pdb", ".pfx",   ".so",    ".sqlite",
    ".ttf",   ".tga", ".wasm", ".webm", ".webp",  ".wav", ".woff",  ".woff2", ".zip",
};

constexpr std::array<std::string_view, 5> kIgnoredNames = {
    "Cargo.lock",        "env-leak-keywords.json", "env-leak-keywords.local.json",
    "package-lock.json", "pnpm-lock.yaml",
};

template <std::size_t Size>
[[nodiscard]] bool contains(const std::array<std::string_view, Size>& values,
                            std::string_view value) noexcept {
    return std::ranges::find(values, value) != values.end();
}

[[nodiscard]] std::string with_forward_slashes(std::string_view path) {
    std::string normalized(path);
    std::ranges::replace(normalized, '\\', '/');
    return normalized;
}

// 正規表現の `.` (s フラグ無し) が一致しない行終端か。
[[nodiscard]] bool is_line_terminator_unit(char16_t unit) noexcept {
    return unit == u'\n' || unit == u'\r' || unit == 0x2028 || unit == 0x2029;
}

} // namespace

namespace detail {

bool is_ignored_directory(std::string_view name) noexcept {
    return contains(kIgnoredDirectories, name);
}

// Node の path.posix.basename と同じ: 末尾の区切りを除いた、最後の区切りより後ろ。
std::string_view posix_basename(std::string_view path) noexcept {
    std::size_t end = path.size();
    while (end > 0 && path[end - 1] == '/') --end;
    const std::size_t separator = path.substr(0, end).rfind('/');
    const std::size_t begin = separator == std::string_view::npos ? 0 : separator + 1;
    return path.substr(begin, end - begin);
}

// Node の path.posix.extname と同じ算法。名前が `.` だけで始まる場合 (".bashrc") や ".."
// は拡張子なし。
std::string_view posix_extname(std::string_view path) noexcept {
    constexpr std::size_t kNone = std::string_view::npos;
    std::size_t start_dot = kNone;
    std::size_t start_part = 0;
    std::size_t end = kNone;
    bool matched_slash = true;
    // 0: 最後の `.` より前をまだ見ていない / 1: `.` だけを見た / -1: `.` 以外の文字を見た
    int pre_dot_state = 0;
    for (std::size_t remaining = path.size(); remaining > 0; --remaining) {
        const std::size_t index = remaining - 1;
        const char character = path[index];
        if (character == '/') {
            if (!matched_slash) {
                start_part = index + 1;
                break;
            }
            continue;
        }
        if (end == kNone) {
            matched_slash = false;
            end = index + 1;
        }
        if (character == '.') {
            if (start_dot == kNone) {
                start_dot = index;
            } else if (pre_dot_state != 1) {
                pre_dot_state = 1;
            }
        } else if (start_dot != kNone) {
            pre_dot_state = -1;
        }
    }
    if (start_dot == kNone || end == kNone || pre_dot_state == 0 ||
        (pre_dot_state == 1 && start_dot == end - 1 && start_dot == start_part + 1)) {
        return {};
    }
    return path.substr(start_dot, end - start_dot);
}

bool should_ignore_file(std::string_view relative_path) {
    const std::string_view name = posix_basename(relative_path);
    if (name.starts_with(".env")) return true;
    if (contains(kIgnoredNames, name)) return true;
    if (name.ends_with(".min.js") || name.ends_with(".min.css")) return true;
    if (name.ends_with(".db-shm") || name.ends_with(".db-wal")) return true;
    return contains(kIgnoredExtensions, common::to_lower(posix_extname(name)));
}

} // namespace detail

PathFilter::PathFilter(std::vector<GlobPattern> patterns) : patterns_(std::move(patterns)) {}

PathFilter PathFilter::create(std::span<const std::string> ignore_patterns) {
    std::vector<GlobPattern> patterns;
    patterns.reserve(ignore_patterns.size());
    for (const std::string& pattern : ignore_patterns) patterns.push_back(compile(pattern));
    return PathFilter(std::move(patterns));
}

// 元の式: pattern の `\` を `/` にし、先頭の `./` か `/` を落としてから、
// `**` → `.*`、`*` → `[^/]*`、`?` → `[^/]`、ほかの文字はそのまま、を `^...$` で囲んで i
// フラグを付ける。 u フラグが無いので、照合の単位は UTF-16 の 1 単位。
PathFilter::GlobPattern PathFilter::compile(std::string_view pattern) {
    std::string normalized = with_forward_slashes(pattern);
    std::string_view body = normalized;
    if (body.starts_with("./")) {
        body.remove_prefix(2);
    } else if (body.starts_with("/")) {
        body.remove_prefix(1);
    }
    const std::u16string units = common::to_utf16(body);
    GlobPattern tokens;
    tokens.reserve(units.size());
    for (std::size_t index = 0; index < units.size(); ++index) {
        const char16_t unit = units[index];
        if (unit == u'*' && index + 1 < units.size() && units[index + 1] == u'*') {
            tokens.push_back(GlobToken{.kind = GlobTokenKind::AnyUnitsAcrossSeparators, .unit = 0});
            ++index;
        } else if (unit == u'*') {
            tokens.push_back(GlobToken{.kind = GlobTokenKind::AnyUnits, .unit = 0});
        } else if (unit == u'?') {
            tokens.push_back(GlobToken{.kind = GlobTokenKind::AnyUnit, .unit = 0});
        } else {
            tokens.push_back(GlobToken{.kind = GlobTokenKind::Literal,
                                       .unit = common::canonicalize_regex_unit(unit)});
        }
    }
    return tokens;
}

// パターンの「何個目まで一致したか」の集合を、パスを 1 単位ずつ読みながら進める。
// 後戻りをしないので、`*` が多いパターンでも時間はパターンの長さ × パスの長さで済む。
bool PathFilter::matches(const GlobPattern& pattern, std::u16string_view path) {
    const auto is_star = [](const GlobToken& token) noexcept {
        return token.kind == GlobTokenKind::AnyUnits ||
               token.kind == GlobTokenKind::AnyUnitsAcrossSeparators;
    };
    // reached[i]: パターンの先頭 i 個が、ここまで読んだパスに一致する。
    std::vector<bool> reached(pattern.size() + 1, false);
    const auto close_over_stars = [&](std::vector<bool>& states) {
        // `*` は 0 個にも一致するので、手前まで届いていれば次へも届く。
        for (std::size_t index = 0; index < pattern.size(); ++index) {
            if (states[index] && is_star(pattern[index])) states[index + 1] = true;
        }
    };
    reached[0] = true;
    close_over_stars(reached);

    std::vector<bool> next(pattern.size() + 1, false);
    for (const char16_t unit : path) {
        next.assign(pattern.size() + 1, false);
        const char16_t canonical = common::canonicalize_regex_unit(unit);
        for (std::size_t index = 0; index < pattern.size(); ++index) {
            if (!reached[index]) continue;
            const GlobToken& token = pattern[index];
            switch (token.kind) {
                case GlobTokenKind::Literal:
                    if (token.unit == canonical) next[index + 1] = true;
                    break;
                case GlobTokenKind::AnyUnit:
                    if (unit != u'/') next[index + 1] = true;
                    break;
                case GlobTokenKind::AnyUnits:
                    if (unit != u'/') next[index] = true;
                    break;
                case GlobTokenKind::AnyUnitsAcrossSeparators:
                    if (!is_line_terminator_unit(unit)) next[index] = true;
                    break;
            }
        }
        close_over_stars(next);
        reached.swap(next);
    }
    return reached[pattern.size()];
}

bool PathFilter::matches_ignore_pattern(std::string_view normalized_path) const {
    if (patterns_.empty()) return false;
    const std::u16string units = common::to_utf16(normalized_path);
    return std::ranges::any_of(patterns_,
                               [&](const GlobPattern& pattern) { return matches(pattern, units); });
}

bool PathFilter::should_ignore(std::string_view relative_path) const {
    const std::string normalized = with_forward_slashes(relative_path);
    // 最後の区切り (ファイル名) を除く各ディレクトリ名を見る。
    std::size_t segment_begin = 0;
    while (true) {
        const std::size_t separator = normalized.find('/', segment_begin);
        if (separator == std::string::npos) break;
        if (detail::is_ignored_directory(
                std::string_view{normalized}.substr(segment_begin, separator - segment_begin))) {
            return true;
        }
        segment_begin = separator + 1;
    }
    return detail::should_ignore_file(normalized) || matches_ignore_pattern(normalized);
}

} // namespace aiformat::leak
