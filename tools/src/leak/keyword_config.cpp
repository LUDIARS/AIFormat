#include "aiformat/leak/keyword_config.h"

#include "aiformat/common/boundary.h"
#include "aiformat/common/file_io.h"
#include "aiformat/common/path_utf8.h"
#include "aiformat/common/text.h"
#include "text_match.h"

#include <algorithm>
#include <cstddef>
#include <set>
#include <utility>

namespace aiformat::leak {

namespace {

using common::Json;
using common::Unexpected;

[[nodiscard]] Unexpected<LeakFailure> invalid_config(std::string message) {
    return make_failure(LeakError::InvalidKeywordConfig, std::move(message));
}

// 失敗の文言は「何番目の語か」だけを言う。値は入れない。
[[nodiscard]] Unexpected<LeakFailure> invalid_keyword(std::string_view what, std::size_t index,
                                                      std::string_view expected) {
    std::string message = "Invalid keyword";
    if (!what.empty()) message.append(" ").append(what);
    message.append(" at index ").append(std::to_string(index));
    message.append(expected.empty() ? "." : ": ").append(expected);
    return invalid_config(std::move(message));
}

constexpr std::string_view kExpectedNonEmptyString = "expected a non-empty string.";

// 文字列のメンバを、前後の空白を落として読む。無い、または文字列でなければ空。
[[nodiscard]] std::string trimmed_string_member(const Json& object, std::string_view key) {
    const auto member = object.find(key);
    if (member == object.end() || !member->is_string()) return {};
    return std::string(common::trim(member->get_ref<const std::string&>()));
}

[[nodiscard]] bool is_keyword_category(FindingKind kind) noexcept {
    return std::ranges::find(kKeywordCategoryKinds, kind) != kKeywordCategoryKinds.end();
}

[[nodiscard]] LeakExpected<Keyword> keyword_from_string(std::string_view raw, std::size_t index) {
    std::string value(common::trim(raw));
    if (value.empty()) return invalid_keyword("value", index, kExpectedNonEmptyString);
    LeakExpected<std::string> digest = detail::private_value_digest(value);
    if (!digest) return Unexpected(std::move(digest).error());
    return Keyword{.id = "keyword:" + *digest,
                   .value = std::move(value),
                   .match = KeywordMatch::Substring,
                   .category = {}};
}

[[nodiscard]] LeakExpected<Keyword> keyword_from_object(const Json& raw, std::size_t index) {
    Keyword keyword{.id = trimmed_string_member(raw, "id"),
                    .value = trimmed_string_member(raw, "value"),
                    .match = KeywordMatch::Substring,
                    .category = {}};
    if (keyword.id.empty()) return invalid_keyword("id", index, kExpectedNonEmptyString);
    if (keyword.value.empty()) return invalid_keyword("value", index, kExpectedNonEmptyString);

    // match が無い・null のときは substring。
    const auto match = raw.find("match");
    if (match != raw.end() && !match->is_null()) {
        const std::string_view name =
            match->is_string() ? std::string_view{match->get_ref<const std::string&>()} : "";
        if (name == "token") {
            keyword.match = KeywordMatch::Token;
        } else if (name != "substring") {
            return invalid_keyword("match", index, R"(expected "substring" or "token".)");
        }
    }

    // machine-name / site-name の固定語は category を持つ。category の無い語は従来どおり。
    const auto category = raw.find("category");
    if (category != raw.end()) {
        const std::optional<FindingKind> kind =
            category->is_string()
                ? finding_kind_from_string(category->get_ref<const std::string&>())
                : std::nullopt;
        if (!kind || !is_keyword_category(*kind)) return invalid_keyword("category", index, {});
        keyword.category = kind;
    }
    return keyword;
}

[[nodiscard]] LeakExpected<Keyword> keyword_from_json(const Json& raw, std::size_t index) {
    if (raw.is_string()) return keyword_from_string(raw.get_ref<const std::string&>(), index);
    if (!raw.is_object()) return invalid_keyword({}, index, "expected a string or object.");
    return keyword_from_object(raw, index);
}

// id の重複と、id が登録語の値を含まないことを確かめる (id
// はレポートに出るので、値を含むと漏れる)。
[[nodiscard]] LeakExpected<void> check_keyword_set(std::span<const Keyword> keywords) {
    std::set<std::string_view> ids;
    for (std::size_t index = 0; index < keywords.size(); ++index) {
        if (!ids.insert(keywords[index].id).second) {
            return invalid_config("Duplicate keyword id at index " + std::to_string(index) + ".");
        }
    }
    std::vector<std::string> lowercase_values;
    lowercase_values.reserve(keywords.size());
    for (const Keyword& keyword : keywords)
        lowercase_values.push_back(common::to_lower(keyword.value));
    for (std::size_t index = 0; index < keywords.size(); ++index) {
        const std::string lowercase_id = common::to_lower(keywords[index].id);
        const bool contains_value =
            std::ranges::any_of(lowercase_values, [&](const std::string& value) {
                return lowercase_id.find(value) != std::string::npos;
            });
        if (contains_value) {
            return invalid_config("Keyword id at index " + std::to_string(index) +
                                  " must not contain a keyword value.");
        }
    }
    return {};
}

struct FoldedCodePoint {
    char32_t folded = 0;
    std::size_t offset = 0;
    std::size_t length = 0;
};

[[nodiscard]] std::vector<FoldedCodePoint> fold_code_points(std::string_view text) {
    std::vector<FoldedCodePoint> folded;
    folded.reserve(text.size());
    std::size_t offset = 0;
    while (offset < text.size()) {
        const common::DecodedCodePoint decoded = common::decode_utf8(text, offset);
        folded.push_back(FoldedCodePoint{.folded = common::fold_case(decoded.code_point),
                                         .offset = offset,
                                         .length = decoded.length});
        offset += decoded.length;
    }
    return folded;
}

// 元の式: text.replace(new RegExp(<value をエスケープしたもの>, "giu"), replacement)。
// i と u のフラグの照合は、コードポイントごとに大文字小文字の同値類が同じかどうかで決まる。
// replacement は文字どおりに入れる (Node 版は replacement の中の `$&`
// などを特別に扱うが、ここでは扱わない。 id に `$&`
// があると、当たった値そのものが出力に戻ってしまうため)。
[[nodiscard]] std::string replace_all_ignoring_case(std::string_view text, std::string_view value,
                                                    std::string_view replacement) {
    const std::vector<FoldedCodePoint> pattern = fold_code_points(value);
    const std::vector<FoldedCodePoint> haystack = fold_code_points(text);
    if (pattern.empty() || pattern.size() > haystack.size()) return std::string(text);

    const auto matches_at = [&](std::size_t start) noexcept {
        for (std::size_t index = 0; index < pattern.size(); ++index) {
            if (haystack[start + index].folded != pattern[index].folded) return false;
        }
        return true;
    };

    std::string result;
    result.reserve(text.size());
    std::size_t position = 0;
    while (position < haystack.size()) {
        if (position + pattern.size() <= haystack.size() && matches_at(position)) {
            result.append(replacement);
            position += pattern.size();
            continue;
        }
        result.append(text.substr(haystack[position].offset, haystack[position].length));
        ++position;
    }
    return result;
}

[[nodiscard]] LeakExpected<std::vector<Keyword>> normalize_json_keywords(const Json& keywords) {
    if (!keywords.is_array())
        return invalid_config("Invalid keyword configuration: keywords must be an array.");
    std::vector<Keyword> normalized;
    normalized.reserve(keywords.size());
    std::size_t index = 0;
    for (const Json& raw : keywords) {
        LeakExpected<Keyword> keyword = keyword_from_json(raw, index);
        if (!keyword) return Unexpected(std::move(keyword).error());
        normalized.push_back(std::move(*keyword));
        ++index;
    }
    LeakExpected<void> checked = check_keyword_set(normalized);
    if (!checked) return Unexpected(std::move(checked).error());
    return normalized;
}

[[nodiscard]] LeakExpected<std::vector<Keyword>> normalize_typed_keywords(
    std::span<const Keyword> keywords) {
    std::vector<Keyword> normalized;
    normalized.reserve(keywords.size());
    for (std::size_t index = 0; index < keywords.size(); ++index) {
        const Keyword& raw = keywords[index];
        Keyword keyword{.id = std::string(common::trim(raw.id)),
                        .value = std::string(common::trim(raw.value)),
                        .match = raw.match,
                        .category = raw.category};
        if (keyword.id.empty()) return invalid_keyword("id", index, kExpectedNonEmptyString);
        if (keyword.value.empty()) return invalid_keyword("value", index, kExpectedNonEmptyString);
        if (keyword.category && !is_keyword_category(*keyword.category))
            return invalid_keyword("category", index, {});
        normalized.push_back(std::move(keyword));
    }
    LeakExpected<void> checked = check_keyword_set(normalized);
    if (!checked) return Unexpected(std::move(checked).error());
    return normalized;
}

[[nodiscard]] LeakExpected<std::vector<std::string>> read_ignore_patterns(const Json& parsed) {
    std::vector<std::string> patterns;
    const auto member = parsed.find("ignore_patterns");
    if (member == parsed.end() || member->is_null()) return patterns;
    const bool all_strings =
        member->is_array() &&
        std::ranges::all_of(*member, [](const Json& pattern) { return pattern.is_string(); });
    if (!all_strings) {
        return invalid_config(
            "Invalid keyword configuration: ignore_patterns must be an array of strings.");
    }
    for (const Json& pattern : *member) {
        const std::string_view trimmed = common::trim(pattern.get_ref<const std::string&>());
        if (!trimmed.empty()) patterns.emplace_back(trimmed);
    }
    return patterns;
}

[[nodiscard]] LeakExpected<KeywordConfig> keyword_config_from_json(const Json& parsed) {
    if (!parsed.is_object())
        return invalid_config("Invalid keyword configuration: expected a JSON object.");

    // 検証の順は Node 版と同じ (ignore_patterns の形 → keywords → categories → workspaceRoots)。
    LeakExpected<std::vector<std::string>> ignore_patterns = read_ignore_patterns(parsed);
    if (!ignore_patterns) return Unexpected(std::move(ignore_patterns).error());
    KeywordConfig config;
    config.ignore_patterns = std::move(*ignore_patterns);

    const auto keywords = parsed.find("keywords");
    if (keywords != parsed.end() && !keywords->is_null()) {
        LeakExpected<std::vector<Keyword>> normalized = normalize_json_keywords(*keywords);
        if (!normalized) return Unexpected(std::move(normalized).error());
        config.keywords = std::move(*normalized);
    }

    const auto categories = parsed.find("categories");
    if (categories != parsed.end()) {
        const LeakExpected<CategoryModes> modes = category_modes_from_json(*categories);
        if (!modes) return Unexpected(modes.error());
        config.categories = *modes;
    }

    // local-path の除外 (ワークスペースルート配下だけの行) に使う。PC
    // のパスなので語ファイルにだけ置く。
    const auto workspace_roots = parsed.find("workspaceRoots");
    if (workspace_roots != parsed.end()) {
        LeakExpected<std::vector<std::string>> roots = workspace_roots_from_json(*workspace_roots);
        if (!roots) return Unexpected(std::move(roots).error());
        config.workspace_roots = std::move(*roots);
    }
    return config;
}

} // namespace

std::string_view to_string(KeywordMatch match) noexcept {
    switch (match) {
        case KeywordMatch::Substring: return "substring";
        case KeywordMatch::Token: return "token";
    }
    return "substring";
}

LeakExpected<std::vector<Keyword>> keywords_from_json(const common::Json& keywords) noexcept {
    return common::guard_boundary(LeakError::Internal,
                                  [&] { return normalize_json_keywords(keywords); });
}

LeakExpected<std::vector<Keyword>> normalize_keywords(std::span<const Keyword> keywords) noexcept {
    return common::guard_boundary(LeakError::Internal,
                                  [&] { return normalize_typed_keywords(keywords); });
}

LeakExpected<std::string> redact_keyword_values(std::string_view text,
                                                std::span<const Keyword> keywords) noexcept {
    return common::guard_boundary(LeakError::Internal, [&]() -> LeakExpected<std::string> {
        if (text.empty()) return std::string();
        LeakExpected<std::vector<Keyword>> normalized = normalize_typed_keywords(keywords);
        if (!normalized) return Unexpected(std::move(normalized).error());
        // 長い語から置き換える (短い語が長い語の一部を先に書き換えないように)。長さは Node 版と同じ
        // UTF-16 の単位で数える。
        std::ranges::stable_sort(*normalized, [](const Keyword& left, const Keyword& right) {
            return common::utf16_length(left.value) > common::utf16_length(right.value);
        });
        std::string redacted(text);
        for (const Keyword& keyword : *normalized) {
            redacted = replace_all_ignoring_case(redacted, keyword.value, "[" + keyword.id + "]");
        }
        return redacted;
    });
}

LeakExpected<KeywordConfig> parse_keyword_config(std::string_view json_text) noexcept {
    return common::guard_boundary(LeakError::Internal, [&]() -> LeakExpected<KeywordConfig> {
        const common::CommonExpected<Json> parsed = common::parse_json(json_text);
        if (!parsed) return invalid_config("Invalid keyword configuration: malformed JSON.");
        return keyword_config_from_json(*parsed);
    });
}

LeakExpected<KeywordConfig> load_keyword_config(std::string_view config_path) noexcept {
    return common::guard_boundary(LeakError::Internal, [&]() -> LeakExpected<KeywordConfig> {
        // 語ファイルはリポジトリの外に置くので、絶対パスを共有ログへ出さない。失敗の文言は固定にする。
        const common::CommonExpected<std::string> text =
            common::read_file(common::path_from_utf8(config_path));
        if (!text)
            return make_failure(LeakError::CannotReadKeywordConfig,
                                "Cannot read keyword configuration.");
        return parse_keyword_config(*text);
    });
}

} // namespace aiformat::leak
