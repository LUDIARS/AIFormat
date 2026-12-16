#pragma once

#include <concepts>
#include <type_traits>

namespace aiformat::common {

// 値を持つ整数型 (bool と文字型を除く)。std::in_range が受け付ける型と同じ範囲。
template <class T>
concept StandardInteger =
    std::integral<T> && !std::same_as<std::remove_cv_t<T>, bool> &&
    !std::same_as<std::remove_cv_t<T>, char> && !std::same_as<std::remove_cv_t<T>, wchar_t> &&
    !std::same_as<std::remove_cv_t<T>, char8_t> && !std::same_as<std::remove_cv_t<T>, char16_t> &&
    !std::same_as<std::remove_cv_t<T>, char32_t>;

} // namespace aiformat::common
