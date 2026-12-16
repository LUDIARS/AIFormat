#pragma once

#include "aiformat/common/macros.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

// UTF-8 の文字列を、移行元の Node 版 (JavaScript の文字列) と同じ結果になるように扱う関数。
//
// 内部の std::string は UTF-8 (§C2.13)。JavaScript の文字列は UTF-16
// なので、長さや切り出しの単位が違う。 「UTF-16 の単位で数える」必要がある箇所 (slice・length
// による並べ替えなど) はここの関数を通す。 Unicode の表 (文字種・大文字小文字) は Node 22 の ICU
// から生成した固定の表で、実行環境のロケールに依存しない。

namespace aiformat::common {

// 1 文字ぶんのデコード結果。不正なバイト列は code_point が U+FFFD、valid が false になる。
struct DecodedCodePoint {
    char32_t code_point = 0;
    std::size_t length = 0; // 消費したバイト数 (1 以上)
    bool valid = false;
};

inline constexpr char32_t kReplacementCharacter = 0xFFFD;

// offset の位置から 1 文字読む。offset は text.size() 未満であること。
// 不正なバイト列は WHATWG の UTF-8 デコーダと同じ単位 (maximal subpart) で 1 つの U+FFFD にする。
[[nodiscard]] DecodedCodePoint decode_utf8(std::string_view text, std::size_t offset) noexcept;

// offset の直前の 1 文字を読む。offset は 1 以上 text.size() 以下であること。
[[nodiscard]] DecodedCodePoint decode_utf8_before(std::string_view text,
                                                  std::size_t offset) noexcept;

void append_utf8(std::string& out, char32_t code_point);

// Buffer.toString("utf8") と同じ: 不正なバイト列を U+FFFD に置き換えた UTF-8 を返す。
[[nodiscard]] std::string to_well_formed_utf8(std::string_view bytes);
[[nodiscard]] bool is_well_formed_utf8(std::string_view bytes) noexcept;

// String.prototype.toLowerCase と同じ (ロケールに依存しない Unicode の既定の小文字化)。
// Node 版の toLocaleLowerCase()
// は実行環境のロケールがトルコ語などのときだけ結果が変わる。こちらは常に同じ結果を返す。
[[nodiscard]] std::string to_lower(std::string_view text);

// ASCII の英字だけを小文字にする。
[[nodiscard]] std::string to_ascii_lower(std::string_view text);
[[nodiscard]] bool equals_ascii_case_insensitive(std::string_view left,
                                                 std::string_view right) noexcept;

// JavaScript の空白 (String.prototype.trim と正規表現の \s が扱う文字) か。
[[nodiscard]] bool is_js_whitespace(char32_t code_point) noexcept;
// 正規表現の `.` が一致しない行終端 (\n \r U+2028 U+2029) か。
[[nodiscard]] bool is_js_line_terminator(char32_t code_point) noexcept;

// String.prototype.trim と同じ。戻り値は text の一部を指す。
[[nodiscard]] std::string_view trim(std::string_view text AIFORMAT_LIFETIMEBOUND) noexcept;

// content.split(/\r?\n/) と同じ。戻り値の各要素は text の一部を指す。
[[nodiscard]] std::vector<std::string_view> split_lines(
    std::string_view text AIFORMAT_LIFETIMEBOUND);

// Unicode の General_Category が L* (文字) か N* (数字) か (正規表現の [\p{L}\p{N}])。
[[nodiscard]] bool is_letter_or_number(char32_t code_point) noexcept;

// 正規表現の u フラグ付き i フラグが同一視する文字の代表 (Unicode simple case folding の同値類)。
[[nodiscard]] char32_t fold_case(char32_t code_point) noexcept;

// 正規表現の u フラグ無し i フラグが同一視する UTF-16 単位の代表 (ECMAScript の Canonicalize)。
[[nodiscard]] char16_t canonicalize_regex_unit(char16_t unit) noexcept;

// UTF-16 に変換する (不正なバイト列は U+FFFD)。String.prototype.length や単位ごとの比較に使う。
[[nodiscard]] std::u16string to_utf16(std::string_view text);
[[nodiscard]] std::size_t utf16_length(std::string_view text) noexcept;

// String.prototype.slice(0, max_units)
// に当たる。サロゲートペアの途中では切らず、その文字の手前で切る (UTF-8
// では半分の文字を表せないため。Node 版はここで孤立サロゲートを作る)。戻り値は text の一部を指す。
[[nodiscard]] std::string_view utf16_prefix(std::string_view text AIFORMAT_LIFETIMEBOUND,
                                            std::size_t max_units) noexcept;

// Array.prototype.sort() の既定の順序 (UTF-16 の単位の辞書順) で left < right か。
[[nodiscard]] bool utf16_less(std::string_view left, std::string_view right);

// String.prototype.localeCompare (ICU の既定の照合順序) に当たる比較。負・0・正を返す。
// ASCII の範囲は ICU と同じ順序 (記号 < 数字 <
// 英字。英字は大文字小文字を区別せずに比べ、同じなら小文字が先)。 ASCII 以外の文字は ICU
// の照合表を持たないので、ASCII の後ろにコードポイント順で並べる (Node 版と順序が違い得る)。
[[nodiscard]] int locale_compare(std::string_view left, std::string_view right) noexcept;

} // namespace aiformat::common
