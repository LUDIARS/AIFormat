#pragma once

#include "aiformat/common/error.h"

#include <string>
#include <string_view>

namespace aiformat::common {

// SHA-256 を小文字の 16 進 64 文字で返す (Node の createHash("sha256").update(data).digest("hex")
// と同じ)。
[[nodiscard]] CommonExpected<std::string> sha256_hex(std::string_view data) noexcept;

} // namespace aiformat::common
