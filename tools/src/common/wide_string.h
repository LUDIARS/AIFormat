#pragma once

#include <string>
#include <string_view>

// UTF-8 と UTF-16 (Windows の wchar_t) の相互変換 (§C2.13)。Windows のソース (*_win.cpp)
// だけが使う。 実体は path_utf8.cpp の Windows 側にあり、ほかの OS ではリンクされない。

namespace aiformat::common::detail {

// 不正な UTF-8 / UTF-16 は例外 (std::invalid_argument) にする。呼び出し側の noexcept
// 境界が失敗に変える。
[[nodiscard]] std::wstring widen(std::string_view utf8);
[[nodiscard]] std::string narrow_utf8(std::wstring_view wide);

} // namespace aiformat::common::detail
