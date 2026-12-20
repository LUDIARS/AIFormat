#pragma once

#include <string_view>

namespace aiformat::stub_scan {

// 一致した種別の文字列リテラル。一致しなければ空。
[[nodiscard]] std::string_view marker(std::string_view line) noexcept;

} // namespace aiformat::stub_scan
