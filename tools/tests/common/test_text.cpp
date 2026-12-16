#include "aiformat/common/text.h"

#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <vector>

// 移行元の Node 版 (JavaScript の文字列) と同じ結果になることを、代表的な入力で確かめる。
// 期待値は Node 22 で同じ式を評価した結果。

namespace {

// NOLINTNEXTLINE(google-build-using-namespace): テスト対象の名前空間 (§C8.1)
using namespace aiformat::common;

TEST(DecodeUtf8, DecodesEachLength) {
    const std::string_view text = "a\xC3\xA9\xE3\x81\x82\xF0\x9F\x98\x80";
    DecodedCodePoint decoded = decode_utf8(text, 0);
    EXPECT_EQ(decoded.code_point, U'a');
    EXPECT_EQ(decoded.length, 1U);
    decoded = decode_utf8(text, 1);
    EXPECT_EQ(decoded.code_point, char32_t{0xE9});
    EXPECT_EQ(decoded.length, 2U);
    decoded = decode_utf8(text, 3);
    EXPECT_EQ(decoded.code_point, char32_t{0x3042});
    EXPECT_EQ(decoded.length, 3U);
    decoded = decode_utf8(text, 6);
    EXPECT_EQ(decoded.code_point, char32_t{0x1F600});
    EXPECT_EQ(decoded.length, 4U);
    EXPECT_TRUE(decoded.valid);
}

TEST(DecodeUtf8, ReadsTheCodePointBeforeAnOffset) {
    const std::string_view text = "a\xC3\xA9\xE3\x81\x82\xF0\x9F\x98\x80";
    EXPECT_EQ(decode_utf8_before(text, 1).code_point, U'a');
    EXPECT_EQ(decode_utf8_before(text, 3).code_point, char32_t{0xE9});
    EXPECT_EQ(decode_utf8_before(text, 6).code_point, char32_t{0x3042});
    EXPECT_EQ(decode_utf8_before(text, 10).code_point, char32_t{0x1F600});
    EXPECT_EQ(decode_utf8_before(text, 10).length, 4U);
    // 途中で切れた並びは 1 つの不正な並びとして読む。
    const DecodedCodePoint truncated = decode_utf8_before("x\xE3\x81", 3);
    EXPECT_FALSE(truncated.valid);
    EXPECT_EQ(truncated.length, 2U);
}

// Buffer.from(bytes).toString("utf8") と同じ置き換え (不正な並びの最長の接頭辞ごとに U+FFFD 1 つ)。
TEST(ToWellFormedUtf8, ReplacesInvalidSequencesLikeNode) {
    const std::string fffd = "\xEF\xBF\xBD";
    EXPECT_EQ(to_well_formed_utf8("plain"), "plain");
    EXPECT_EQ(to_well_formed_utf8("a\xFF"
                                  "b"),
              "a" + fffd + "b");
    EXPECT_EQ(to_well_formed_utf8("\xC3"), fffd); // 途中で終わる 2 バイト
    EXPECT_EQ(to_well_formed_utf8("\xE3\x81"), fffd); // 途中で終わる 3 バイト (1 つにまとまる)
    EXPECT_EQ(to_well_formed_utf8("\xE3\x81"
                                  "A"),
              fffd + "A");
    EXPECT_EQ(to_well_formed_utf8("\xC0\xAF"), fffd + fffd);            // 冗長な符号化
    EXPECT_EQ(to_well_formed_utf8("\xE0\x80\x80"), fffd + fffd + fffd); // 冗長な 3 バイト
    EXPECT_EQ(to_well_formed_utf8("\xED\xA0\x80"), fffd + fffd + fffd); // サロゲート
    EXPECT_EQ(to_well_formed_utf8("\xF4\x90\x80\x80"),
              fffd + fffd + fffd + fffd);                    // U+10FFFF より大きい
    EXPECT_EQ(to_well_formed_utf8("\xF0\x9F\x98"), fffd);    // 途中で終わる 4 バイト
    EXPECT_EQ(to_well_formed_utf8("\x80\x80"), fffd + fffd); // 先頭に来られないバイト
    EXPECT_TRUE(is_well_formed_utf8("a\xC3\xA9\xF0\x9F\x98\x80"));
    EXPECT_FALSE(is_well_formed_utf8("\xF0\x9F\x98"));
}

TEST(ToLower, LowersAsciiAndUnicodeLetters) {
    EXPECT_EQ(to_lower("HiddenProject-42_X"), "hiddenproject-42_x");
    EXPECT_EQ(to_lower("ÀÉÎÕÜ"), "àéîõü");
    EXPECT_EQ(to_lower("ΑΒΓ"), "αβγ");
    EXPECT_EQ(to_lower("ПРИВЕТ"), "привет");
    EXPECT_EQ(to_lower("ＡＢＣ"), "ａｂｃ");         // 全角の英字
    EXPECT_EQ(to_lower("日本語かな"), "日本語かな"); // 大文字小文字の無い文字はそのまま
    EXPECT_EQ(to_lower("\xF0\x90\x90\x80"), "\xF0\x90\x90\xA8"); // U+10400 → U+10428 (BMP の外)
}

// "İ".toLowerCase() は 2 文字 (i + U+0307)。Kelvin 記号 (U+212A) は k になる。
TEST(ToLower, HandlesCodePointsThatChangeLength) {
    EXPECT_EQ(to_lower("\xC4\xB0"), "i\xCC\x87");
    EXPECT_EQ(to_lower("\xE2\x84\xAA"), "k");
    EXPECT_EQ(to_lower("\xC3\x9F"), "\xC3\x9F"); // ß は小文字のまま
}

// "ΟΔΟΣ".toLowerCase() === "οδος" (語末のシグマ)。語中と単独では σ。
TEST(ToLower, AppliesFinalSigma) {
    EXPECT_EQ(to_lower("ΟΔΟΣ"), "οδος");
    EXPECT_EQ(to_lower("ΟΣΟ"), "οσο");
    EXPECT_EQ(to_lower("Σ"), "σ");
    EXPECT_EQ(to_lower("ΑΣ ΒΣ."), "ας βς.");
    EXPECT_EQ(to_lower("AΣ"), "aς");
    EXPECT_EQ(to_lower("AΣ'B"), "aσ'b"); // ' は読み飛ばす文字で、その先に文字が続く
}

TEST(ToLower, ReplacesInvalidBytes) {
    EXPECT_EQ(to_lower("A\xFF"
                       "B"),
              "a\xEF\xBF\xBD"
              "b");
}

TEST(AsciiCase, LowersOnlyAscii) {
    EXPECT_EQ(to_ascii_lower("AbC-É"), "abc-É");
    EXPECT_TRUE(equals_ascii_case_insensitive("Users", "uSERS"));
    EXPECT_FALSE(equals_ascii_case_insensitive("Users", "User"));
    EXPECT_FALSE(equals_ascii_case_insensitive("É", "é"));
}

// String.prototype.trim が落とす文字。
TEST(Trim, RemovesJavaScriptWhitespace) {
    EXPECT_EQ(trim("  a b \t\r\n"), "a b");
    EXPECT_EQ(trim("\xC2\xA0\xE3\x80\x80x\xEF\xBB\xBF\xE2\x80\xA8"),
              "x"); // NBSP、全角空白、BOM、U+2028
    EXPECT_EQ(trim(" \t\n"), "");
    EXPECT_EQ(trim(""), "");
    EXPECT_EQ(trim("\xE2\x80\x8Bx"), "\xE2\x80\x8Bx"); // U+200B (ゼロ幅空白) は空白ではない
    EXPECT_EQ(trim(std::string_view("\0x\0", 3)),
              std::string_view("\0x\0", 3)); // NUL は空白ではない
}

TEST(JsWhitespace, MatchesTheEcmaScriptSet) {
    for (const char32_t code_point : {0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x20, 0xA0, 0x1680, 0x2000,
                                      0x200A, 0x2028, 0x2029, 0x202F, 0x205F, 0x3000, 0xFEFF}) {
        EXPECT_TRUE(is_js_whitespace(code_point)) << static_cast<unsigned long>(code_point);
    }
    for (const char32_t code_point : {0x00, 0x08, 0x0E, 0x1F, 0x85, 0x180E, 0x200B, 0x2060}) {
        EXPECT_FALSE(is_js_whitespace(code_point)) << static_cast<unsigned long>(code_point);
    }
    EXPECT_TRUE(is_js_line_terminator(U'\n'));
    EXPECT_TRUE(is_js_line_terminator(char32_t{0x2029}));
    EXPECT_FALSE(is_js_line_terminator(char32_t{0x0B}));
}

// "a\r\nb\n\nc".split(/\r?\n/)
TEST(SplitLines, SplitsOnLfAndCrLf) {
    EXPECT_EQ(split_lines("a\r\nb\n\nc"), (std::vector<std::string_view>{"a", "b", "", "c"}));
    EXPECT_EQ(split_lines(""), (std::vector<std::string_view>{""}));
    EXPECT_EQ(split_lines("a\n"), (std::vector<std::string_view>{"a", ""}));
    EXPECT_EQ(split_lines("a\rb"),
              (std::vector<std::string_view>{"a\rb"})); // 単独の CR では切らない
    EXPECT_EQ(split_lines("a\r\r\nb"), (std::vector<std::string_view>{"a\r", "b"}));
}

// /[\p{L}\p{N}]/u
TEST(LetterOrNumber, FollowsUnicodeCategories) {
    for (const char32_t code_point :
         {U'a', U'Z', U'0', U'é', char32_t{0x3042}, char32_t{0x4E2D}, char32_t{0x0661},
          char32_t{0x00B2}, char32_t{0x2167}, char32_t{0x1D400}}) {
        EXPECT_TRUE(is_letter_or_number(code_point)) << static_cast<unsigned long>(code_point);
    }
    for (const char32_t code_point : {U'_', U'-', U' ', U'.', char32_t{0x3001}, char32_t{0x0301},
                                      char32_t{0x1F600}, char32_t{0xFFFD}, char32_t{0x10FFFF}}) {
        EXPECT_FALSE(is_letter_or_number(code_point)) << static_cast<unsigned long>(code_point);
    }
}

// /x/iu が同一視する文字。
TEST(FoldCase, GroupsCharactersThatMatchUnderTheUnicodeIgnoreCaseFlag) {
    EXPECT_EQ(fold_case(U'A'), fold_case(U'a'));
    EXPECT_EQ(fold_case(U'é'), fold_case(U'É'));
    EXPECT_EQ(fold_case(char32_t{0x03A3}), fold_case(char32_t{0x03C3})); // Σ σ
    EXPECT_EQ(fold_case(char32_t{0x03C2}), fold_case(char32_t{0x03C3})); // ς σ
    EXPECT_EQ(fold_case(char32_t{0x212A}), fold_case(U'k'));             // Kelvin 記号と k
    EXPECT_EQ(fold_case(char32_t{0x017F}), fold_case(U's'));             // 長い s と s
    EXPECT_NE(fold_case(U'a'), fold_case(U'b'));
    EXPECT_NE(fold_case(char32_t{0x0130}), fold_case(U'i')); // İ は i と同一視されない
    EXPECT_EQ(fold_case(char32_t{0x3042}), char32_t{0x3042});
}

// /x/i (u フラグ無し) が同一視する UTF-16 の単位。
TEST(CanonicalizeRegexUnit, GroupsUnitsThatMatchUnderTheLegacyIgnoreCaseFlag) {
    EXPECT_EQ(canonicalize_regex_unit(u'a'), canonicalize_regex_unit(u'A'));
    EXPECT_EQ(canonicalize_regex_unit(u'é'), canonicalize_regex_unit(u'É'));
    // 非 ASCII を ASCII へ写す対応は使わない (長い s と s、Kelvin 記号と k は別)。
    EXPECT_NE(canonicalize_regex_unit(char16_t{0x017F}), canonicalize_regex_unit(u's'));
    EXPECT_NE(canonicalize_regex_unit(char16_t{0x212A}), canonicalize_regex_unit(u'k'));
    EXPECT_EQ(canonicalize_regex_unit(u'/'), u'/');
}

TEST(Utf16, CountsAndCutsInUtf16Units) {
    EXPECT_EQ(utf16_length("abc"), 3U);
    EXPECT_EQ(utf16_length("日本"), 2U);
    EXPECT_EQ(utf16_length("a\xF0\x9F\x98\x80"), 3U); // BMP の外は 2 単位
    EXPECT_EQ(to_utf16("a\xF0\x9F\x98\x80"),
              (std::u16string{u'a', char16_t{0xD83D}, char16_t{0xDE00}}));
    EXPECT_EQ(utf16_prefix("abcdef", 3), "abc");
    EXPECT_EQ(utf16_prefix("日本語", 2), "日本");
    EXPECT_EQ(utf16_prefix("abc", 10), "abc");
    EXPECT_EQ(utf16_prefix("abc", 0), "");
    // サロゲートペアの途中では切らず、その文字の手前で切る。
    EXPECT_EQ(utf16_prefix("a\xF0\x9F\x98\x80"
                           "b",
                           2),
              "a");
    EXPECT_EQ(utf16_prefix("a\xF0\x9F\x98\x80"
                           "b",
                           3),
              "a\xF0\x9F\x98\x80");
}

// ["b", "a", "B", "ab", "", "é", "\u{1F600}", "\uFF21"].sort() の順。
TEST(Utf16, OrdersLikeTheDefaultArraySort) {
    EXPECT_TRUE(utf16_less("", "a"));
    EXPECT_TRUE(utf16_less("B", "a"));
    EXPECT_TRUE(utf16_less("a", "ab"));
    EXPECT_TRUE(utf16_less("ab", "b"));
    EXPECT_TRUE(utf16_less("b", "é"));
    EXPECT_FALSE(utf16_less("a", "a"));
    // UTF-16 の単位で比べるので、BMP の外 (サロゲート 0xD83D) は U+FF21
    // より前に来る。コードポイント順とは逆。
    EXPECT_TRUE(utf16_less("\xF0\x9F\x98\x80", "\xEF\xBC\xA1"));
    EXPECT_FALSE(utf16_less("\xEF\xBC\xA1", "\xF0\x9F\x98\x80"));
    EXPECT_TRUE(utf16_less("\xF0\x9F\x98\x80", "\xF0\x9F\x98\x81"));
}

// String.prototype.localeCompare の ASCII の範囲の順。
TEST(LocaleCompare, OrdersAsciiLikeIcu) {
    EXPECT_LT(locale_compare("a", "b"), 0);
    EXPECT_GT(locale_compare("b", "a"), 0);
    EXPECT_EQ(locale_compare("abc", "abc"), 0);
    EXPECT_LT(locale_compare("a", "A"), 0); // 同じ文字なら小文字が先
    EXPECT_LT(locale_compare("A", "b"), 0); // 大文字小文字より文字の種類が先
    EXPECT_LT(locale_compare("a", "B"), 0);
    EXPECT_LT(locale_compare("1", "a"), 0);    // 数字は英字より前
    EXPECT_LT(locale_compare("-", "1"), 0);    // 記号は数字より前
    EXPECT_LT(locale_compare("_", "-"), 0);    // _ は - より前
    EXPECT_LT(locale_compare("ab", "abc"), 0); // 前方一致なら短いほうが先
    EXPECT_LT(locale_compare("keyword", "local-path"), 0);
    EXPECT_LT(locale_compare("local-path", "private-ip"), 0);
    EXPECT_LT(locale_compare("Org/A", "Org/B"), 0);
    EXPECT_LT(locale_compare("C:/workspace/PublicDocs", "C:/workspace/PublicDocs-feature"), 0);
    EXPECT_LT(locale_compare("aB", "Ab"), 0); // 最初に違う位置の大文字小文字で決まる
}

} // namespace
