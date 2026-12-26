#pragma once

#include "aiformat/common/error.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace aiformat::stub_scan {

struct Finding {
    std::string path{};
    std::uint64_t line = 0;
    std::string kind{};
};

// git diff --no-prefix の統一差分を読む。パスは Git の引用を保つ。
[[nodiscard]] common::CommonExpected<std::vector<Finding>> scan(std::string_view patch) noexcept;

} // namespace aiformat::stub_scan
