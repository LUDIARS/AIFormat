#pragma once

#include "aiformat/common/error.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace aiformat::stub {

struct Finding {
    std::string path{};
    std::uint64_t line = 0;
    std::string kind{};
    bool operator==(const Finding& other) const = default;
};

// git diff --no-prefix --output-indicator-new=> のパッチを読む。所見は差分の順。
[[nodiscard]] common::CommonExpected<std::vector<Finding>> scan_patch(
    std::string_view patch) noexcept;

} // namespace aiformat::stub
