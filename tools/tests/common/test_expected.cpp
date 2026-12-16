#include "aiformat/common/error.h"
#include "aiformat/common/expected.h"

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <type_traits>
#include <utility>

// Expected の契約テスト (§C5.1)。std::expected の部分集合として同じ意味で動くことを確かめる。

namespace {

using aiformat::common::CommonError;
using aiformat::common::CommonExpected;
using aiformat::common::CommonFailure;
using aiformat::common::Expected;
using aiformat::common::make_failure;
using aiformat::common::Unexpected;

enum class SampleError { Broken, Missing };

// 例外を投げる value() と、std::expected に無いメンバは持たない。
template <class T>
concept HasValueMember = requires(T expected) { expected.value(); };
static_assert(!HasValueMember<Expected<int, SampleError>>);
static_assert(!HasValueMember<Expected<void, SampleError>>);

// エラーから値への取り違えが起きないように、Unexpected を経由しないエラーの代入は通らない。
static_assert(std::is_constructible_v<Expected<int, SampleError>, int>);
static_assert(std::is_constructible_v<Expected<int, SampleError>, Unexpected<SampleError>>);
static_assert(!std::is_constructible_v<Expected<int, SampleError>, SampleError>);
static_assert(!std::is_default_constructible_v<Expected<int, SampleError>>);
static_assert(std::is_default_constructible_v<Expected<void, SampleError>>);
static_assert(std::is_nothrow_move_constructible_v<Expected<std::string, SampleError>>);

Expected<int, SampleError> parse_positive(int value) {
    if (value <= 0) return Unexpected(SampleError::Broken);
    return value;
}

TEST(Expected, HoldsAValue) {
    const Expected<int, SampleError> result = parse_positive(7);
    ASSERT_TRUE(result.has_value());
    EXPECT_TRUE(static_cast<bool>(result));
    EXPECT_EQ(*result, 7);
    EXPECT_EQ(result.value_or(-1), 7);
}

TEST(Expected, HoldsAnError) {
    const Expected<int, SampleError> result = parse_positive(0);
    ASSERT_FALSE(result.has_value());
    EXPECT_FALSE(static_cast<bool>(result));
    EXPECT_EQ(result.error(), SampleError::Broken);
    EXPECT_EQ(result.value_or(-1), -1);
}

TEST(Expected, ArrowReachesMembersOfTheValue) {
    Expected<std::string, SampleError> result = std::string("abc");
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->size(), 3U);
    result->push_back('d');
    EXPECT_EQ(*result, "abcd");
}

TEST(Expected, MovesAMoveOnlyValueOut) {
    Expected<std::unique_ptr<int>, SampleError> result = std::make_unique<int>(5);
    ASSERT_TRUE(result.has_value());
    const std::unique_ptr<int> taken = std::move(*result);
    ASSERT_NE(taken, nullptr);
    EXPECT_EQ(*taken, 5);
}

TEST(Expected, MovesTheErrorOut) {
    CommonExpected<int> result = make_failure(CommonError::InvalidArgument, "bad input");
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, CommonError::InvalidArgument);
    const CommonFailure failure = std::move(result).error();
    EXPECT_EQ(failure.message, "bad input");
}

TEST(Expected, ConvertsTheErrorTypeOfUnexpected) {
    // Unexpected<const char*> から std::string のエラーへ。
    const Expected<int, std::string> result = Unexpected("broken");
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), "broken");
}

TEST(Expected, VoidSuccessAndFailure) {
    const Expected<void, SampleError> success;
    EXPECT_TRUE(success.has_value());
    EXPECT_TRUE(static_cast<bool>(success));

    const Expected<void, SampleError> failure = Unexpected(SampleError::Missing);
    ASSERT_FALSE(failure.has_value());
    EXPECT_EQ(failure.error(), SampleError::Missing);
}

TEST(Expected, CopiesKeepTheState) {
    const Expected<std::string, SampleError> value = std::string("kept");
    // NOLINTNEXTLINE(performance-unnecessary-copy-initialization): コピーの結果を確かめる (§C3.2)
    const Expected<std::string, SampleError> value_copy = value;
    ASSERT_TRUE(value_copy.has_value());
    EXPECT_EQ(*value_copy, "kept");

    const Expected<std::string, SampleError> error = Unexpected(SampleError::Missing);
    // NOLINTNEXTLINE(performance-unnecessary-copy-initialization): コピーの結果を確かめる (§C3.2)
    const Expected<std::string, SampleError> error_copy = error;
    ASSERT_FALSE(error_copy.has_value());
    EXPECT_EQ(error_copy.error(), SampleError::Missing);
}

TEST(Expected, MakeFailureUsesTheErrorNameWhenNoMessageIsGiven) {
    const CommonExpected<int> result = make_failure(CommonError::FileNotFound);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().message, aiformat::common::to_string(CommonError::FileNotFound));
}

// 値の無い Expected から値を取り出すのは契約違反。未定義動作にせず、その場で止める (§C5.8)。
TEST(ExpectedDeathTest, DereferencingAnErrorStopsTheProcess) {
    const Expected<int, SampleError> result = Unexpected(SampleError::Broken);
    EXPECT_DEATH(static_cast<void>(*result), "contract violation");
}

TEST(ExpectedDeathTest, ReadingTheErrorOfAValueStopsTheProcess) {
    const Expected<int, SampleError> result = 1;
    EXPECT_DEATH(static_cast<void>(result.error()), "contract violation");
}

} // namespace
