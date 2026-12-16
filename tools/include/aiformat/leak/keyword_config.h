#pragma once

#include "aiformat/common/json.h"
#include "aiformat/leak/error.h"
#include "aiformat/leak/host_identifiers.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// 登録語 (キーワード) の設定。移行元: scripts/leak-checker/keyword-config.mjs。
//
// 登録語の値 (Keyword::value) は秘密。レポート・ログ・失敗の文言には id だけを出し、値を出さない。

namespace aiformat::leak {

enum class KeywordMatch : std::uint8_t { Substring, Token };

[[nodiscard]] std::string_view to_string(KeywordMatch match) noexcept;

struct Keyword {
    std::string id{};    // レポートに出してよい名前
    std::string value{}; // 秘密。出力に出さない
    KeywordMatch match = KeywordMatch::Substring;
    // machine-name / site-name の固定語だけが持つ。無い語は従来の語 (FindingKind::Keyword 扱い)。
    std::optional<FindingKind> category{};
};

struct KeywordConfig {
    std::vector<Keyword> keywords{};
    std::vector<std::string> ignore_patterns{};
    CategoryModes categories{};
    std::vector<std::string> workspace_roots{}; // normalize_workspace_roots 済み
};

// 語ファイルの keywords (文字列か { id, value, match?, category? } の配列) を検証して正規化する。
// 文字列だけの語の id は "keyword:" + SHA-256(小文字にした値) の先頭 12 桁。
// 失敗 (InvalidKeywordConfig) の文言は何番目の語かだけを言い、値を含まない。
[[nodiscard]] LeakExpected<std::vector<Keyword>> keywords_from_json(
    const common::Json& keywords) noexcept;

// 型のある語の並びを同じ規則で検証し直す (前後の空白を落とす、id の重複、id
// が語の値を含まないこと)。
[[nodiscard]] LeakExpected<std::vector<Keyword>> normalize_keywords(
    std::span<const Keyword> keywords) noexcept;

// text の中の登録語の値を、大文字小文字を区別せずに `[<id>]`
// へ置き換える。長い語から順に置き換える。 text が空ならそのまま返す (語の検証もしない)。
[[nodiscard]] LeakExpected<std::string> redact_keyword_values(
    std::string_view text, std::span<const Keyword> keywords) noexcept;

// 語ファイルの中身 (JSON) を読む。
[[nodiscard]] LeakExpected<KeywordConfig> parse_keyword_config(std::string_view json_text) noexcept;

// 語ファイルを読む。config_path は UTF-8。失敗の文言にパスを含めない
// (語ファイルはリポジトリの外に置く)。
[[nodiscard]] LeakExpected<KeywordConfig> load_keyword_config(
    std::string_view config_path) noexcept;

} // namespace aiformat::leak
