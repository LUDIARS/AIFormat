#include "text_match.h"

#include "aiformat/common/sha256.h"
#include "aiformat/common/text.h"

#include <cstddef>
#include <utility>

namespace aiformat::leak::detail {

namespace {

constexpr std::size_t kDigestLength = 12;

// 元の式は text[index] (UTF-16 の 1 単位) を /[\p{L}\p{N}_]/u で調べる。
// BMP
// の外の文字はサロゲートの片方だけを見ることになり、文字にも数字にもならない。その結果に合わせる。
[[nodiscard]] bool is_token_code_point(char32_t code_point) noexcept {
    if (code_point >= 0x10000) return false;
    return code_point == U'_' || common::is_letter_or_number(code_point);
}

[[nodiscard]] bool has_token_boundaries(std::string_view text, std::size_t start,
                                        std::size_t end) noexcept {
    if (start > 0 && is_token_code_point(common::decode_utf8_before(text, start).code_point))
        return false;
    if (end < text.size() && is_token_code_point(common::decode_utf8(text, end).code_point))
        return false;
    return true;
}

} // namespace

LeakExpected<std::string> private_value_digest(std::string_view value) {
    common::CommonExpected<std::string> digest = common::sha256_hex(common::to_lower(value));
    if (!digest) return common::Unexpected(to_leak_failure(LeakError::Internal, digest.error()));
    digest->resize(kDigestLength);
    return std::move(*digest);
}

bool includes_keyword(std::string_view lowercase_text, std::string_view lowercase_value,
                      KeywordMatch match) noexcept {
    if (match == KeywordMatch::Substring)
        return lowercase_text.find(lowercase_value) != std::string_view::npos;

    std::size_t start = lowercase_text.find(lowercase_value);
    while (start != std::string_view::npos) {
        if (has_token_boundaries(lowercase_text, start, start + lowercase_value.size()))
            return true;
        // 検証を通った語は空にならない。空の語が来ても終わるように、末尾に達したら打ち切る。
        if (start >= lowercase_text.size()) break;
        start = lowercase_text.find(lowercase_value, start + 1);
    }
    return false;
}

LeakFailure to_leak_failure(LeakError code, const common::CommonFailure& failure) {
    return LeakFailure{.code = code, .message = failure.message};
}

} // namespace aiformat::leak::detail
