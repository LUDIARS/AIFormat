#include "aiformat/leak/host_identifiers.h"

#include "aiformat/common/boundary.h"
#include "aiformat/common/text.h"

#include <algorithm>
#include <cstddef>
#include <optional>

// 移行元の正規表現は後読み (lookbehind) を使うので std::regex では書けない。1
// 文字ずつ読む照合を手で書いている。 各関数のコメントに、対応する元の正規表現を載せる。

namespace aiformat::leak {

namespace {

[[nodiscard]] bool is_digit(char character) noexcept {
    return character >= '0' && character <= '9';
}
[[nodiscard]] bool is_alpha(char character) noexcept {
    return (character >= 'A' && character <= 'Z') || (character >= 'a' && character <= 'z');
}
// 正規表現の \w (u フラグ無し): [A-Za-z0-9_]。
[[nodiscard]] bool is_word(char character) noexcept {
    return is_alpha(character) || is_digit(character) || character == '_';
}
[[nodiscard]] bool is_separator(char character) noexcept {
    return character == '\\' || character == '/';
}

[[nodiscard]] bool is_private_host_address(const std::array<unsigned int, 4>& octets) noexcept {
    if (std::ranges::any_of(octets, [](unsigned int octet) noexcept { return octet > 255; }))
        return false;
    const unsigned int a = octets[0];
    const unsigned int b = octets[1];
    const unsigned int d = octets[3];
    // 末尾 .0 / .255 はネットワーク・ブロードキャストの表記で、具体的なホストではない。
    if (d == 0 || d == 255) return false;
    if (a == 10) return true;
    if (a == 172) return b >= 16 && b <= 31;
    if (a == 192) return b == 168;
    if (a == 100) return b >= 64 && b <= 127; // Tailscale (CGNAT)
    if (a == 169) return b == 254;
    // 127/8・0.0.0.0・文書用範囲 (192.0.2/24 など) と公開アドレスは対象外。
    return false;
}

// start から `\d{1,3}\.\d{1,3}\.\d{1,3}\.\d{1,3}(?!\w|\.\d|\/\d)` を読む。
// 各 \d{1,3} は数字の並び全体でなければならない (4
// 桁以上の並びは、どこで切っても後ろに数字が残って失敗する)。 一致したら、終わりの位置を返す。
[[nodiscard]] std::optional<std::size_t> match_ipv4_at(
    std::string_view line, std::size_t start, std::array<unsigned int, 4>& octets) noexcept {
    std::size_t position = start;
    for (std::size_t index = 0; index < octets.size(); ++index) {
        unsigned int value = 0;
        std::size_t digits = 0;
        while (position < line.size() && is_digit(line[position])) {
            if (digits < 3) value = value * 10 + static_cast<unsigned int>(line[position] - '0');
            ++digits;
            ++position;
        }
        if (digits < 1 || digits > 3) return std::nullopt;
        octets.at(index) = value;
        if (index + 1 < octets.size()) {
            if (position >= line.size() || line[position] != '.') return std::nullopt;
            ++position;
        }
    }
    if (position < line.size()) {
        const char next = line[position];
        if (is_word(next)) return std::nullopt;
        const bool digit_follows = position + 1 < line.size() && is_digit(line[position + 1]);
        if ((next == '.' || next == '/') && digit_follows)
            return std::nullopt; // 長い版数表記と CIDR
    }
    return position;
}

// パスの 1 区切りに入らない文字か。
// DRIVE_PATH の区切り: [^\\/\s"'`<>|*?:;,()\[\]]  (allow_backslash = false, strict = true)
// POSIX_HOME の名前:   [^/\s"'`<>]                 (allow_backslash = true,  strict = false)
// FULL_HOME_PATH の 2 段目以降: [^/\s"'`<>|*?:;,()[\]] (allow_backslash = true, strict = true)
[[nodiscard]] bool ends_segment(char32_t code_point, bool allow_backslash, bool strict) noexcept {
    if (common::is_js_whitespace(code_point)) return true;
    switch (code_point) {
        case U'/':
        case U'"':
        case U'\'':
        case U'`':
        case U'<':
        case U'>': return true;
        case U'\\': return !allow_backslash;
        case U'|':
        case U'*':
        case U'?':
        case U':':
        case U';':
        case U',':
        case U'(':
        case U')':
        case U'[':
        case U']': return strict;
        default: return false;
    }
}

// start から、区切りに入る文字が続くかぎり読んで、終わりの位置を返す。
[[nodiscard]] std::size_t segment_end(std::string_view line, std::size_t start,
                                      bool allow_backslash, bool strict) noexcept {
    std::size_t position = start;
    while (position < line.size()) {
        const common::DecodedCodePoint decoded = common::decode_utf8(line, position);
        if (ends_segment(decoded.code_point, allow_backslash, strict)) break;
        position += decoded.length;
    }
    return position;
}

[[nodiscard]] std::size_t skip_separators(std::string_view line, std::size_t start) noexcept {
    std::size_t position = start;
    while (position < line.size() && is_separator(line[position])) ++position;
    return position;
}

// `(?<![A-Za-z0-9_])[A-Za-z]:` が start にあるか。
[[nodiscard]] bool starts_drive(std::string_view line, std::size_t start) noexcept {
    if (start + 1 >= line.size() || !is_alpha(line[start]) || line[start + 1] != ':') return false;
    return start == 0 || !is_word(line[start - 1]);
}

struct DrivePathMatchView {
    std::size_t end = 0;
    std::string_view first;
    std::optional<std::string_view> second;
};

// DRIVE_PATH: (?<![A-Za-z0-9_])[A-Za-z]:(?:\\{1,2}|/)+(SEG)(?:(?:\\{1,2}|/)+(SEG))?
[[nodiscard]] std::optional<DrivePathMatchView> match_drive_path_at(std::string_view line,
                                                                    std::size_t start) noexcept {
    if (!starts_drive(line, start)) return std::nullopt;
    const std::size_t first_begin = skip_separators(line, start + 2);
    if (first_begin == start + 2) return std::nullopt; // 区切りが 1 つも無い
    const std::size_t first_end = segment_end(line, first_begin, false, true);
    DrivePathMatchView match{
        .end = first_end, .first = line.substr(first_begin, first_end - first_begin), .second = {}};
    const std::size_t second_begin = skip_separators(line, first_end);
    if (second_begin != first_end) {
        const std::size_t second_end = segment_end(line, second_begin, false, true);
        match.second = line.substr(second_begin, second_end - second_begin);
        match.end = second_end;
    }
    return match;
}

// プレースホルダ (`<name>`、`${VAR}`、`%VAR%`、`{name}`) で始まる区切りは実在のパスではない。
[[nodiscard]] bool is_placeholder_segment(std::string_view segment) noexcept {
    if (segment.empty()) return true;
    const char first = segment.front();
    return first == '<' || first == '$' || first == '%' || first == '{';
}

[[nodiscard]] bool has_concrete_drive_path(std::string_view line) noexcept {
    std::size_t position = 0;
    while (position < line.size()) {
        const std::optional<DrivePathMatchView> match = match_drive_path_at(line, position);
        if (!match) {
            ++position;
            continue;
        }
        position = match->end;
        if (is_placeholder_segment(match->first)) continue;
        // `C:\Users\<name>` は名前の部分が実在かどうかで判断する。
        if (common::equals_ascii_case_insensitive(match->first, "users") &&
            is_placeholder_segment(match->second.value_or(std::string_view{}))) {
            continue;
        }
        return true;
    }
    return false;
}

// `(?<![\w.~\-/])\/(Users|home)\/` が start にあれば、その直後の位置を返す。
[[nodiscard]] std::optional<std::size_t> match_home_prefix_at(std::string_view line,
                                                              std::size_t start) noexcept {
    if (start >= line.size() || line[start] != '/') return std::nullopt;
    if (start > 0) {
        const char previous = line[start - 1];
        if (is_word(previous) || previous == '.' || previous == '~' || previous == '-' ||
            previous == '/') {
            return std::nullopt;
        }
    }
    const std::string_view rest = line.substr(start + 1);
    for (const std::string_view directory :
         {std::string_view{"Users/"}, std::string_view{"home/"}}) {
        if (rest.starts_with(directory)) return start + 1 + directory.size();
    }
    return std::nullopt;
}

struct HomePathMatchView {
    std::size_t end = 0;
    std::string_view name;
};

// POSIX_HOME: (?<![\w.~\-/])\/(Users|home)\/([^/\s"'`<>]*)\/
[[nodiscard]] std::optional<HomePathMatchView> match_home_path_at(std::string_view line,
                                                                  std::size_t start) noexcept {
    const std::optional<std::size_t> name_begin = match_home_prefix_at(line, start);
    if (!name_begin) return std::nullopt;
    const std::size_t name_end = segment_end(line, *name_begin, true, false);
    if (name_end >= line.size() || line[name_end] != '/') return std::nullopt;
    return HomePathMatchView{.end = name_end + 1,
                             .name = line.substr(*name_begin, name_end - *name_begin)};
}

[[nodiscard]] bool has_concrete_home_path(std::string_view line) noexcept {
    std::size_t position = 0;
    while (position < line.size()) {
        const std::optional<HomePathMatchView> match = match_home_path_at(line, position);
        if (!match) {
            ++position;
            continue;
        }
        if (!is_placeholder_segment(match->name)) return true;
        position = match->end;
    }
    return false;
}

// FULL_DRIVE_PATH: (?<![A-Za-z0-9_])[A-Za-z]:(?:(?:\\{1,2}|/)+SEG)*
// ドライブの後ろに区切りが続くかぎり、区切りと SEG の文字をまとめて読む。
[[nodiscard]] std::optional<std::size_t> match_full_drive_path_at(std::string_view line,
                                                                  std::size_t start) noexcept {
    if (!starts_drive(line, start)) return std::nullopt;
    std::size_t position = start + 2;
    while (position < line.size() && is_separator(line[position])) {
        position = segment_end(line, skip_separators(line, position), false, true);
    }
    return position;
}

// FULL_HOME_PATH: (?<![\w.~\-/])\/(?:Users|home)\/[^/\s"'`<>]*(?:\/[^/\s"'`<>|*?:;,()[\]]*)*
[[nodiscard]] std::optional<std::size_t> match_full_home_path_at(std::string_view line,
                                                                 std::size_t start) noexcept {
    const std::optional<std::size_t> name_begin = match_home_prefix_at(line, start);
    if (!name_begin) return std::nullopt;
    std::size_t position = segment_end(line, *name_begin, true, false);
    while (position < line.size() && line[position] == '/') {
        position = segment_end(line, position + 1, true, true);
    }
    return position;
}

// 区切りを `/` にそろえ、重複と末尾の区切りを落として小文字にする。
[[nodiscard]] std::string normalize_path_for_root(std::string_view path) {
    std::string normalized;
    normalized.reserve(path.size());
    for (const char character : path) {
        const char unified = character == '\\' ? '/' : character;
        if (unified == '/' && !normalized.empty() && normalized.back() == '/') continue;
        normalized.push_back(unified);
    }
    if (!normalized.empty() && normalized.back() == '/') normalized.pop_back();
    return common::to_lower(normalized);
}

// ドライブ直下や `/` 直下の 1 段をルートにすると、ほとんどのパスが除外される。2 段以上を求める。
// 元の正規表現: ^[a-z]:\/[^/]  または  ^\/[^/]+\/[^/]
[[nodiscard]] bool is_valid_workspace_root(std::string_view root) noexcept {
    if (root.size() >= 4 && root[0] >= 'a' && root[0] <= 'z' && root[1] == ':' && root[2] == '/' &&
        root[3] != '/') {
        return true;
    }
    if (root.size() < 4 || root[0] != '/' || root[1] == '/') return false;
    const std::size_t second_slash = root.find('/', 1);
    return second_slash != std::string_view::npos && second_slash + 1 < root.size() &&
           root[second_slash + 1] != '/';
}

[[nodiscard]] bool is_under_root(std::string_view path, std::span<const std::string> roots) {
    const std::string normalized = normalize_path_for_root(path);
    return std::ranges::any_of(roots, [&](const std::string& root) {
        if (normalized == root) return true;
        return normalized.size() > root.size() && normalized.starts_with(root) &&
               normalized[root.size()] == '/';
    });
}

[[nodiscard]] LeakExpected<std::string> normalize_workspace_root(std::string_view value) {
    std::string root = normalize_path_for_root(common::trim(value));
    if (!is_valid_workspace_root(root)) {
        return make_failure(LeakError::InvalidWorkspaceRoots,
                            "Confidential term workspaceRoots lists an invalid root.");
    }
    return root;
}

// JavaScript の配列の添字に当たる鍵 ("0"、"12" など) か。Object.entries
// はこの形の鍵を先に列挙する。
[[nodiscard]] bool is_array_index_key(std::string_view key) noexcept {
    if (key.empty() || key.size() > 10 || !std::ranges::all_of(key, is_digit)) return false;
    if (key.size() > 1 && key.front() == '0') return false;
    return key.size() < 10 || key <= std::string_view{"4294967294"};
}

[[nodiscard]] CategoryMode* mode_slot(CategoryModes& modes, FindingKind kind) noexcept {
    switch (kind) {
        case FindingKind::PrivateIp: return &modes.private_ip;
        case FindingKind::LocalPath: return &modes.local_path;
        case FindingKind::MachineName: return &modes.machine_name;
        case FindingKind::SiteName: return &modes.site_name;
        case FindingKind::Keyword: return nullptr;
    }
    return nullptr;
}

[[nodiscard]] std::optional<CategoryMode> category_mode_from_string(
    std::string_view name) noexcept {
    if (name == "advisory") return CategoryMode::Advisory;
    if (name == "enforce") return CategoryMode::Enforce;
    if (name == "off") return CategoryMode::Off;
    return std::nullopt;
}

// 値は文字列 ("enforce") か、mode を持つオブジェクト ({ "mode": "enforce" })。
[[nodiscard]] std::optional<CategoryMode> read_category_mode(const common::Json& value) {
    if (value.is_string()) return category_mode_from_string(value.get_ref<const std::string&>());
    if (!value.is_object()) return std::nullopt;
    const auto mode = value.find("mode");
    if (mode == value.end() || !mode->is_string()) return std::nullopt;
    return category_mode_from_string(mode->get_ref<const std::string&>());
}

} // namespace

std::string_view to_string(FindingKind kind) noexcept {
    switch (kind) {
        case FindingKind::Keyword: return "keyword";
        case FindingKind::PrivateIp: return "private-ip";
        case FindingKind::LocalPath: return "local-path";
        case FindingKind::MachineName: return "machine-name";
        case FindingKind::SiteName: return "site-name";
    }
    return "keyword";
}

std::optional<FindingKind> finding_kind_from_string(std::string_view name) noexcept {
    for (const FindingKind kind :
         {FindingKind::Keyword, FindingKind::PrivateIp, FindingKind::LocalPath,
          FindingKind::MachineName, FindingKind::SiteName}) {
        if (to_string(kind) == name) return kind;
    }
    return std::nullopt;
}

std::string_view to_string(CategoryMode mode) noexcept {
    switch (mode) {
        case CategoryMode::Advisory: return "advisory";
        case CategoryMode::Enforce: return "enforce";
        case CategoryMode::Off: return "off";
    }
    return "advisory";
}

std::optional<CategoryMode> category_mode(const CategoryModes& modes, FindingKind kind) noexcept {
    switch (kind) {
        case FindingKind::PrivateIp: return modes.private_ip;
        case FindingKind::LocalPath: return modes.local_path;
        case FindingKind::MachineName: return modes.machine_name;
        case FindingKind::SiteName: return modes.site_name;
        case FindingKind::Keyword: return std::nullopt;
    }
    return std::nullopt;
}

// IPV4: (?<![\w.])(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})(?!\w|\.\d|\/\d)
bool contains_private_ip(std::string_view line) noexcept {
    if (line.size() < 7) return false;
    std::size_t position = 0;
    while (position < line.size()) {
        const bool can_start =
            is_digit(line[position]) &&
            (position == 0 || (!is_word(line[position - 1]) && line[position - 1] != '.'));
        std::array<unsigned int, 4> octets{};
        const std::optional<std::size_t> end =
            can_start ? match_ipv4_at(line, position, octets) : std::nullopt;
        if (!end) {
            ++position;
            continue;
        }
        if (is_private_host_address(octets)) return true;
        position = *end;
    }
    return false;
}

bool contains_local_path(std::string_view line) noexcept {
    if (line.size() < 3) return false;
    return has_concrete_drive_path(line) || has_concrete_home_path(line);
}

bool detector_matches(const Detector& detector, std::string_view line) noexcept {
    switch (detector.kind) {
        case FindingKind::PrivateIp: return contains_private_ip(line);
        case FindingKind::LocalPath: return contains_local_path(line);
        case FindingKind::Keyword:
        case FindingKind::MachineName:
        case FindingKind::SiteName: return false;
    }
    return false;
}

LeakExpected<std::vector<std::string>> workspace_roots_from_json(const common::Json& raw) noexcept {
    return common::guard_boundary(
        LeakError::Internal, [&]() -> LeakExpected<std::vector<std::string>> {
            if (!raw.is_array()) {
                return make_failure(LeakError::InvalidWorkspaceRoots,
                                    "Confidential term workspaceRoots must be an array.");
            }
            std::vector<std::string> roots;
            roots.reserve(raw.size());
            for (const common::Json& value : raw) {
                // 文字列でない要素は空のルートとして扱い、下の検査で落とす。
                const std::string_view text =
                    value.is_string() ? std::string_view{value.get_ref<const std::string&>()}
                                      : std::string_view{};
                LeakExpected<std::string> root = normalize_workspace_root(text);
                if (!root) return common::Unexpected(std::move(root).error());
                roots.push_back(std::move(*root));
            }
            return roots;
        });
}

LeakExpected<std::vector<std::string>> normalize_workspace_roots(
    std::span<const std::string> raw) noexcept {
    return common::guard_boundary(
        LeakError::Internal, [&]() -> LeakExpected<std::vector<std::string>> {
            std::vector<std::string> roots;
            roots.reserve(raw.size());
            for (const std::string& value : raw) {
                LeakExpected<std::string> root = normalize_workspace_root(value);
                if (!root) return common::Unexpected(std::move(root).error());
                roots.push_back(std::move(*root));
            }
            return roots;
        });
}

bool local_paths_all_under_roots(std::string_view line, std::span<const std::string> roots) {
    if (roots.empty()) return false;
    std::size_t concrete = 0;
    std::size_t position = 0;
    while (position < line.size()) {
        const std::optional<std::size_t> end = match_full_drive_path_at(line, position);
        if (!end) {
            ++position;
            continue;
        }
        const std::string_view path = line.substr(position, *end - position);
        position = *end;
        if (!has_concrete_drive_path(path)) continue;
        if (!is_under_root(path, roots)) return false;
        ++concrete;
    }
    position = 0;
    while (position < line.size()) {
        const std::optional<std::size_t> end = match_full_home_path_at(line, position);
        if (!end) {
            ++position;
            continue;
        }
        const std::string_view path = line.substr(position, *end - position);
        position = *end;
        // 元の式は末尾の `/` までを求めるので、区切りを足してから確かめる。
        if (!has_concrete_home_path(std::string(path) + "/")) continue;
        if (!is_under_root(path, roots)) return false;
        ++concrete;
    }
    return concrete > 0;
}

std::vector<Detector> enabled_builtin_detectors(const CategoryModes& modes) {
    std::vector<Detector> detectors;
    for (const FindingKind kind : kBuiltinDetectorKinds) {
        if (category_mode(modes, kind) == CategoryMode::Off) continue;
        detectors.push_back(Detector{.id = std::string(to_string(kind)), .kind = kind});
    }
    return detectors;
}

LeakExpected<CategoryModes> category_modes_from_json(const common::Json& raw) noexcept {
    return common::guard_boundary(LeakError::Internal, [&]() -> LeakExpected<CategoryModes> {
        if (!raw.is_object()) {
            return make_failure(LeakError::InvalidCategories,
                                "Confidential term categories must be an object.");
        }
        const auto unknown_category = [] {
            return make_failure(LeakError::InvalidCategories,
                                "Confidential term categories lists an unknown category.");
        };
        // Node 版 (Object.entries)
        // は数字だけの鍵を先に見る。そのような鍵は必ず知らない種類なので、先に落とす。
        for (const auto& entry : raw.items()) {
            if (is_array_index_key(entry.key())) return unknown_category();
        }
        CategoryModes modes;
        for (const auto& entry : raw.items()) {
            const std::optional<FindingKind> kind = finding_kind_from_string(entry.key());
            CategoryMode* slot = kind ? mode_slot(modes, *kind) : nullptr;
            if (slot == nullptr) return unknown_category();
            const std::optional<CategoryMode> mode = read_category_mode(entry.value());
            if (!mode) {
                return make_failure(
                    LeakError::InvalidCategories,
                    "Confidential term category mode must be advisory, enforce, or off.");
            }
            *slot = *mode;
        }
        return modes;
    });
}

} // namespace aiformat::leak
