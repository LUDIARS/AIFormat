#include "aiformat/common/arguments.h"

#include "aiformat/common/macros.h"

#include <algorithm>
#include <charconv>
#include <string>
#include <system_error>
#include <utility>

namespace aiformat::common {

CommonExpected<std::uint64_t> parse_non_negative_integer(std::string_view text) noexcept {
    const bool all_digits = !text.empty() && std::ranges::all_of(text, [](char character) noexcept {
        return character >= '0' && character <= '9';
    });
    if (!all_digits)
        return Unexpected(CommonFailure{.code = CommonError::InvalidArgument, .message = {}});
    std::uint64_t value = 0;
    const std::from_chars_result parsed =
        std::from_chars(text.data(), text.data() + text.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() ||
        value > kMaxSafeInteger) {
        return Unexpected(CommonFailure{.code = CommonError::InvalidArgument, .message = {}});
    }
    return value;
}

ArgumentCursor::ArgumentCursor(std::vector<std::string> arguments) noexcept
    : arguments_(std::move(arguments)) {}

bool ArgumentCursor::done() const noexcept { return position_ >= arguments_.size(); }

const std::string& ArgumentCursor::next() noexcept {
    AIFORMAT_EXPECTS(!done());
    return arguments_[position_++];
}

CommonExpected<std::string> ArgumentCursor::value_for(std::string_view option) {
    if (done())
        return make_failure(CommonError::InvalidArgument,
                            std::string(option) + " requires a value.");
    return arguments_[position_++];
}

} // namespace aiformat::common
