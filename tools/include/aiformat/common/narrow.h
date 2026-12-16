#pragma once

#include "aiformat/common/concepts.h"

#include <optional>
#include <utility>

namespace aiformat::common {

// 整数を別の整数型へ変換する。値が変わる変換 (切り詰め・符号の反転) は nullopt を返す (§C2.6)。
template <StandardInteger To, StandardInteger From>
[[nodiscard]] constexpr std::optional<To> narrow(From value) noexcept {
    if (!std::in_range<To>(value)) return std::nullopt;
    return static_cast<To>(value);
}

} // namespace aiformat::common
