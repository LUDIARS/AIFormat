#include "aiformat/common/text.h"

#include "unicode_tables.h"

#include <algorithm>
#include <cstdint>
#include <span>

namespace aiformat::common {

namespace {

constexpr char32_t kMaxCodePoint = 0x10FFFF;
constexpr char32_t kCapitalSigma = 0x03A3;
constexpr char32_t kSmallSigma = 0x03C3;
constexpr char32_t kSmallFinalSigma = 0x03C2;
constexpr char32_t kCapitalIWithDot = 0x0130;
constexpr char32_t kCombiningDotAbove = 0x0307;

[[nodiscard]] unsigned char byte_at(std::string_view text, std::size_t offset) noexcept {
    return static_cast<unsigned char>(text[offset]);
}

[[nodiscard]] bool in_range(unsigned char byte, unsigned char low, unsigned char high) noexcept {
    return byte >= low && byte <= high;
}

[[nodiscard]] DecodedCodePoint invalid_sequence(std::size_t length) noexcept {
    return DecodedCodePoint{.code_point = kReplacementCharacter, .length = length, .valid = false};
}

[[nodiscard]] bool contains(std::span<const detail::CodePointRange> ranges,
                            char32_t code_point) noexcept {
    const auto after =
        std::upper_bound(ranges.begin(), ranges.end(), code_point,
                         [](char32_t value, const detail::CodePointRange& range) noexcept {
                             return value < range.first;
                         });
    if (after == ranges.begin()) return false;
    return code_point <= std::prev(after)->last;
}

// 表に対応があれば写した先を、無ければ code_point をそのまま返す。
[[nodiscard]] char32_t map_code_point(std::span<const detail::CaseMappingRange> mappings,
                                      char32_t code_point) noexcept {
    const auto after =
        std::upper_bound(mappings.begin(), mappings.end(), code_point,
                         [](char32_t value, const detail::CaseMappingRange& mapping) noexcept {
                             return value < mapping.first;
                         });
    if (after == mappings.begin()) return code_point;
    const detail::CaseMappingRange& mapping = *std::prev(after);
    if (code_point > mapping.last) return code_point;
    if ((code_point - mapping.first) % mapping.step != 0) return code_point;
    const std::int64_t mapped = static_cast<std::int64_t>(code_point) + mapping.delta;
    if (mapped < 0 || mapped > static_cast<std::int64_t>(kMaxCodePoint)) return code_point;
    return static_cast<char32_t>(mapped);
}

// Unicode の Final_Sigma: 直前に (Case_Ignorable を飛ばして) Cased があり、直後に (同じく飛ばして)
// Cased が無い。
[[nodiscard]] bool is_final_sigma(std::string_view text, std::size_t sigma_offset,
                                  std::size_t sigma_length) noexcept {
    bool preceded_by_cased = false;
    std::size_t before = sigma_offset;
    while (before > 0) {
        const DecodedCodePoint previous = decode_utf8_before(text, before);
        before -= previous.length;
        if (contains(detail::case_ignorable_ranges(), previous.code_point)) continue;
        preceded_by_cased = contains(detail::cased_ranges(), previous.code_point);
        break;
    }
    if (!preceded_by_cased) return false;

    std::size_t after = sigma_offset + sigma_length;
    while (after < text.size()) {
        const DecodedCodePoint next = decode_utf8(text, after);
        after += next.length;
        if (contains(detail::case_ignorable_ranges(), next.code_point)) continue;
        return !contains(detail::cased_ranges(), next.code_point);
    }
    return true;
}

// Array.prototype.sort() の比較で、コードポイントの先頭の UTF-16 単位に当たる値。
[[nodiscard]] char32_t leading_utf16_unit(char32_t code_point) noexcept {
    if (code_point < 0x10000) return code_point;
    return 0xD800 + ((code_point - 0x10000) >> 10U);
}

constexpr std::uint32_t kNonAsciiCollationBase = 1000;

[[nodiscard]] std::uint32_t collation_primary(char32_t code_point) noexcept {
    const std::span<const std::uint8_t> ascii = detail::ascii_collation_primary();
    if (code_point < ascii.size()) return ascii[code_point];
    return kNonAsciiCollationBase + static_cast<std::uint32_t>(code_point);
}

// 照合で無視されない次の文字を読む。無ければ false。
[[nodiscard]] bool next_collation_element(std::string_view text, std::size_t& offset,
                                          char32_t& code_point, std::uint32_t& primary) noexcept {
    while (offset < text.size()) {
        const DecodedCodePoint decoded = decode_utf8(text, offset);
        offset += decoded.length;
        const std::uint32_t weight = collation_primary(decoded.code_point);
        if (weight == 0) continue;
        code_point = decoded.code_point;
        primary = weight;
        return true;
    }
    return false;
}

[[nodiscard]] bool is_ascii_upper(char32_t code_point) noexcept {
    return code_point >= U'A' && code_point <= U'Z';
}
[[nodiscard]] bool is_ascii_lower(char32_t code_point) noexcept {
    return code_point >= U'a' && code_point <= U'z';
}

} // namespace

DecodedCodePoint decode_utf8(std::string_view text, std::size_t offset) noexcept {
    AIFORMAT_EXPECTS(offset < text.size());
    const unsigned char lead = byte_at(text, offset);
    if (lead < 0x80) return DecodedCodePoint{.code_point = lead, .length = 1, .valid = true};

    std::size_t needed = 0;
    char32_t code_point = 0;
    unsigned char second_low = 0x80;
    unsigned char second_high = 0xBF;
    if (in_range(lead, 0xC2, 0xDF)) {
        needed = 1;
        code_point = lead & 0x1FU;
    } else if (in_range(lead, 0xE0, 0xEF)) {
        needed = 2;
        code_point = lead & 0x0FU;
        if (lead == 0xE0) second_low = 0xA0;  // 冗長な符号化を除く
        if (lead == 0xED) second_high = 0x9F; // サロゲートを除く
    } else if (in_range(lead, 0xF0, 0xF4)) {
        needed = 3;
        code_point = lead & 0x07U;
        if (lead == 0xF0) second_low = 0x90;  // 冗長な符号化を除く
        if (lead == 0xF4) second_high = 0x8F; // U+10FFFF を超える値を除く
    } else {
        return invalid_sequence(1);
    }

    for (std::size_t index = 1; index <= needed; ++index) {
        if (offset + index >= text.size()) return invalid_sequence(index);
        const unsigned char continuation = byte_at(text, offset + index);
        const unsigned char low = index == 1 ? second_low : static_cast<unsigned char>(0x80);
        const unsigned char high = index == 1 ? second_high : static_cast<unsigned char>(0xBF);
        if (!in_range(continuation, low, high)) return invalid_sequence(index);
        code_point = (code_point << 6U) | (continuation & 0x3FU);
    }
    return DecodedCodePoint{.code_point = code_point, .length = needed + 1, .valid = true};
}

DecodedCodePoint decode_utf8_before(std::string_view text, std::size_t offset) noexcept {
    AIFORMAT_EXPECTS(offset >= 1 && offset <= text.size());
    // 長いほうから試す。offset でちょうど終わる並びを見つけたらそれが直前の 1 文字。
    const std::size_t longest = std::min<std::size_t>(offset, 4);
    for (std::size_t length = longest; length >= 2; --length) {
        const DecodedCodePoint decoded = decode_utf8(text.substr(0, offset), offset - length);
        if (decoded.length == length) return decoded;
    }
    return decode_utf8(text.substr(0, offset), offset - 1);
}

void append_utf8(std::string& out, char32_t code_point) {
    if (code_point > kMaxCodePoint || (code_point >= 0xD800 && code_point <= 0xDFFF)) {
        code_point = kReplacementCharacter;
    }
    if (code_point < 0x80) {
        out.push_back(static_cast<char>(code_point));
    } else if (code_point < 0x800) {
        out.push_back(static_cast<char>(0xC0U | (code_point >> 6U)));
        out.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
    } else if (code_point < 0x10000) {
        out.push_back(static_cast<char>(0xE0U | (code_point >> 12U)));
        out.push_back(static_cast<char>(0x80U | ((code_point >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
    } else {
        out.push_back(static_cast<char>(0xF0U | (code_point >> 18U)));
        out.push_back(static_cast<char>(0x80U | ((code_point >> 12U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | ((code_point >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
    }
}

std::string to_well_formed_utf8(std::string_view bytes) {
    if (is_well_formed_utf8(bytes)) return std::string(bytes);
    std::string out;
    out.reserve(bytes.size());
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const DecodedCodePoint decoded = decode_utf8(bytes, offset);
        if (decoded.valid) {
            out.append(bytes.substr(offset, decoded.length));
        } else {
            append_utf8(out, kReplacementCharacter);
        }
        offset += decoded.length;
    }
    return out;
}

bool is_well_formed_utf8(std::string_view bytes) noexcept {
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        if (byte_at(bytes, offset) < 0x80) {
            ++offset;
            continue;
        }
        const DecodedCodePoint decoded = decode_utf8(bytes, offset);
        if (!decoded.valid) return false;
        offset += decoded.length;
    }
    return true;
}

std::string to_lower(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    std::size_t offset = 0;
    while (offset < text.size()) {
        const unsigned char lead = byte_at(text, offset);
        if (lead < 0x80) {
            out.push_back(lead >= 'A' && lead <= 'Z' ? static_cast<char>(lead + ('a' - 'A'))
                                                     : static_cast<char>(lead));
            ++offset;
            continue;
        }
        const DecodedCodePoint decoded = decode_utf8(text, offset);
        if (decoded.code_point == kCapitalIWithDot) {
            append_utf8(out, U'i');
            append_utf8(out, kCombiningDotAbove);
        } else if (decoded.code_point == kCapitalSigma) {
            append_utf8(
                out, is_final_sigma(text, offset, decoded.length) ? kSmallFinalSigma : kSmallSigma);
        } else {
            append_utf8(out, map_code_point(detail::lowercase_mappings(), decoded.code_point));
        }
        offset += decoded.length;
    }
    return out;
}

std::string to_ascii_lower(std::string_view text) {
    std::string out(text);
    for (char& character : out) {
        if (character >= 'A' && character <= 'Z')
            character = static_cast<char>(character + ('a' - 'A'));
    }
    return out;
}

bool equals_ascii_case_insensitive(std::string_view left, std::string_view right) noexcept {
    if (left.size() != right.size()) return false;
    for (std::size_t index = 0; index < left.size(); ++index) {
        char a = left[index];
        char b = right[index];
        if (a >= 'A' && a <= 'Z') a = static_cast<char>(a + ('a' - 'A'));
        if (b >= 'A' && b <= 'Z') b = static_cast<char>(b + ('a' - 'A'));
        if (a != b) return false;
    }
    return true;
}

bool is_js_whitespace(char32_t code_point) noexcept {
    if (code_point >= 0x0009 && code_point <= 0x000D) return true;
    if (code_point >= 0x2000 && code_point <= 0x200A) return true;
    switch (code_point) {
        case 0x0020:
        case 0x00A0:
        case 0x1680:
        case 0x2028:
        case 0x2029:
        case 0x202F:
        case 0x205F:
        case 0x3000:
        case 0xFEFF: return true;
        default: return false;
    }
}

bool is_js_line_terminator(char32_t code_point) noexcept {
    return code_point == U'\n' || code_point == U'\r' || code_point == 0x2028 ||
           code_point == 0x2029;
}

std::string_view trim(std::string_view text) noexcept {
    std::size_t begin = 0;
    while (begin < text.size()) {
        const DecodedCodePoint decoded = decode_utf8(text, begin);
        if (!decoded.valid || !is_js_whitespace(decoded.code_point)) break;
        begin += decoded.length;
    }
    std::size_t end = text.size();
    while (end > begin) {
        const DecodedCodePoint decoded = decode_utf8_before(text, end);
        if (!decoded.valid || !is_js_whitespace(decoded.code_point)) break;
        end -= decoded.length;
    }
    return text.substr(begin, end - begin);
}

std::vector<std::string_view> split_lines(std::string_view text) {
    std::vector<std::string_view> lines;
    std::size_t line_start = 0;
    while (true) {
        const std::size_t newline = text.find('\n', line_start);
        if (newline == std::string_view::npos) {
            lines.push_back(text.substr(line_start));
            return lines;
        }
        std::size_t line_end = newline;
        if (line_end > line_start && text[line_end - 1] == '\r') --line_end;
        lines.push_back(text.substr(line_start, line_end - line_start));
        line_start = newline + 1;
    }
}

bool is_letter_or_number(char32_t code_point) noexcept {
    if (code_point < 0x80) {
        return (code_point >= U'0' && code_point <= U'9') || is_ascii_upper(code_point) ||
               is_ascii_lower(code_point);
    }
    return contains(detail::letter_or_number_ranges(), code_point);
}

char32_t fold_case(char32_t code_point) noexcept {
    return map_code_point(detail::case_fold_mappings(), code_point);
}

char16_t canonicalize_regex_unit(char16_t unit) noexcept {
    const char32_t mapped = map_code_point(detail::regex_upper_unit_mappings(), unit);
    if (mapped > 0xFFFF) return unit;
    return static_cast<char16_t>(mapped);
}

std::u16string to_utf16(std::string_view text) {
    std::u16string out;
    out.reserve(text.size());
    std::size_t offset = 0;
    while (offset < text.size()) {
        const DecodedCodePoint decoded = decode_utf8(text, offset);
        offset += decoded.length;
        if (decoded.code_point < 0x10000) {
            out.push_back(static_cast<char16_t>(decoded.code_point));
        } else {
            const char32_t shifted = decoded.code_point - 0x10000;
            out.push_back(static_cast<char16_t>(0xD800 + (shifted >> 10U)));
            out.push_back(static_cast<char16_t>(0xDC00 + (shifted & 0x3FFU)));
        }
    }
    return out;
}

std::size_t utf16_length(std::string_view text) noexcept {
    std::size_t units = 0;
    std::size_t offset = 0;
    while (offset < text.size()) {
        const DecodedCodePoint decoded = decode_utf8(text, offset);
        offset += decoded.length;
        units += decoded.code_point < 0x10000 ? 1 : 2;
    }
    return units;
}

std::string_view utf16_prefix(std::string_view text, std::size_t max_units) noexcept {
    std::size_t units = 0;
    std::size_t offset = 0;
    while (offset < text.size()) {
        const DecodedCodePoint decoded = decode_utf8(text, offset);
        const std::size_t width = decoded.code_point < 0x10000 ? 1 : 2;
        if (width > max_units - units) break;
        units += width;
        offset += decoded.length;
    }
    return text.substr(0, offset);
}

bool utf16_less(std::string_view left, std::string_view right) {
    std::size_t left_offset = 0;
    std::size_t right_offset = 0;
    while (left_offset < left.size() && right_offset < right.size()) {
        const DecodedCodePoint a = decode_utf8(left, left_offset);
        const DecodedCodePoint b = decode_utf8(right, right_offset);
        if (a.code_point != b.code_point) {
            const char32_t a_unit = leading_utf16_unit(a.code_point);
            const char32_t b_unit = leading_utf16_unit(b.code_point);
            // 先頭の単位が同じなのは、どちらも BMP
            // の外で上位サロゲートが同じ場合だけ。そのときは下位で決まる。
            if (a_unit != b_unit) return a_unit < b_unit;
            return a.code_point < b.code_point;
        }
        left_offset += a.length;
        right_offset += b.length;
    }
    return left_offset >= left.size() && right_offset < right.size();
}

int locale_compare(std::string_view left, std::string_view right) noexcept {
    // 1 回目: 一次の重み (文字の種類)
    // だけで比べる。大文字小文字の違いは、最初に見つけた位置を覚えておく。
    int case_difference = 0;
    std::size_t left_offset = 0;
    std::size_t right_offset = 0;
    while (true) {
        char32_t left_code_point = 0;
        char32_t right_code_point = 0;
        std::uint32_t left_primary = 0;
        std::uint32_t right_primary = 0;
        const bool has_left =
            next_collation_element(left, left_offset, left_code_point, left_primary);
        const bool has_right =
            next_collation_element(right, right_offset, right_code_point, right_primary);
        if (!has_left || !has_right) {
            if (has_left) return 1;
            if (has_right) return -1;
            break;
        }
        if (left_primary != right_primary) return left_primary < right_primary ? -1 : 1;
        if (case_difference == 0 && left_code_point != right_code_point) {
            // 一次の重みが同じで文字が違うのは、ASCII の英字の大文字と小文字の組だけ。小文字が先。
            if (is_ascii_lower(left_code_point) && is_ascii_upper(right_code_point))
                case_difference = -1;
            if (is_ascii_upper(left_code_point) && is_ascii_lower(right_code_point))
                case_difference = 1;
        }
    }
    return case_difference;
}

} // namespace aiformat::common
