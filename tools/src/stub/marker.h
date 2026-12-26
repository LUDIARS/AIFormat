#pragma once

#include <string_view>

namespace aiformat::stub {

// 最初の印の種別。除外した行と印のない行は空。
[[nodiscard]] std::string_view first_marker(std::string_view line) noexcept;

} // namespace aiformat::stub
