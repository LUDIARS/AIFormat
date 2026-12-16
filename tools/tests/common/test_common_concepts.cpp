#include "aiformat/common/concepts.h"
#include "aiformat/common/narrow.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>

// concept の肯定例と否定例 (§C3.5) と、narrow の境界値。コンパイルが通ること自体が検査になる。

namespace {

using aiformat::common::narrow;
using aiformat::common::StandardInteger;

static_assert(StandardInteger<int>);
static_assert(StandardInteger<unsigned char>);
static_assert(StandardInteger<signed char>);
static_assert(StandardInteger<std::int64_t>);
static_assert(StandardInteger<std::uint64_t>);
static_assert(StandardInteger<const int>);

static_assert(!StandardInteger<bool>);
static_assert(!StandardInteger<char>);
static_assert(!StandardInteger<wchar_t>);
static_assert(!StandardInteger<char8_t>);
static_assert(!StandardInteger<char16_t>);
static_assert(!StandardInteger<char32_t>);
static_assert(!StandardInteger<float>);
static_assert(!StandardInteger<double>);
static_assert(!StandardInteger<int*>);

// 0・最小値・最大値と、その 1 つ外側。
static_assert(narrow<std::uint8_t>(0) == std::uint8_t{0});
static_assert(narrow<std::uint8_t>(255) == std::uint8_t{255});
static_assert(!narrow<std::uint8_t>(256).has_value());
static_assert(!narrow<std::uint8_t>(-1).has_value());
static_assert(narrow<std::int8_t>(-128) == std::int8_t{-128});
static_assert(narrow<std::int8_t>(127) == std::int8_t{127});
static_assert(!narrow<std::int8_t>(-129).has_value());
static_assert(!narrow<std::int8_t>(128).has_value());
static_assert(!narrow<std::int64_t>(std::numeric_limits<std::uint64_t>::max()).has_value());
static_assert(narrow<std::uint64_t>(std::numeric_limits<std::int64_t>::max()).has_value());
static_assert(!narrow<std::uint64_t>(std::numeric_limits<std::int64_t>::min()).has_value());
static_assert(narrow<int>(std::numeric_limits<int>::min()) == std::numeric_limits<int>::min());

TEST(Narrow, KeepsValuesThatFit) {
    const std::int64_t wide = 1234;
    const auto narrowed = narrow<std::int16_t>(wide);
    ASSERT_TRUE(narrowed.has_value());
    EXPECT_EQ(*narrowed, 1234);
}

TEST(Narrow, RejectsValuesThatWouldChange) {
    const std::int64_t wide = 70000;
    EXPECT_FALSE(narrow<std::int16_t>(wide).has_value());
    const int negative = -5;
    EXPECT_FALSE(narrow<unsigned int>(negative).has_value());
}

} // namespace
