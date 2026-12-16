#include "aiformat/common/arguments.h"
#include "aiformat/common/environment.h"

#include <gtest/gtest.h>

#include <array>
#include <string>
#include <vector>

namespace {

using aiformat::common::ArgumentCursor;
using aiformat::common::CommonError;
using aiformat::common::kMaxSafeInteger;
using aiformat::common::main_arguments;
using aiformat::common::parse_non_negative_integer;

TEST(ParseNonNegativeInteger, AcceptsDecimalDigitsOnly) {
    EXPECT_EQ(*parse_non_negative_integer("0"), 0U);
    EXPECT_EQ(*parse_non_negative_integer("5"), 5U);
    EXPECT_EQ(*parse_non_negative_integer("007"), 7U);
    EXPECT_EQ(*parse_non_negative_integer("9007199254740991"), kMaxSafeInteger);
}

// history-audit.test.mjs: "rejects partial or unsafe history limits" が --limit に渡していた値。
// (引数の解釈そのものはアプリ側に置く。ここでは整数の読み取りだけを確かめる。)
TEST(ParseNonNegativeInteger, RejectsPartialOrUnsafeHistoryLimits) {
    for (const std::string_view text : {"5commits", "1.5", "999999999999999999999999"}) {
        const auto parsed = parse_non_negative_integer(text);
        ASSERT_FALSE(parsed.has_value()) << text;
        EXPECT_EQ(parsed.error().code, CommonError::InvalidArgument);
    }
}

TEST(ParseNonNegativeInteger, RejectsSignsSpacesAndOverflow) {
    for (const std::string_view text : {"", " 5", "5 ", "+5", "-5", "0x10", "1e3",
                                        "9007199254740992", "18446744073709551616", "５"}) {
        EXPECT_FALSE(parse_non_negative_integer(text).has_value()) << text;
    }
}

TEST(ArgumentCursor, ReadsArgumentsInOrder) {
    ArgumentCursor cursor({"--org", "Example", "--json"});
    ASSERT_FALSE(cursor.done());
    EXPECT_EQ(cursor.next(), "--org");
    const auto value = cursor.value_for("--org");
    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(*value, "Example");
    EXPECT_EQ(cursor.next(), "--json");
    EXPECT_TRUE(cursor.done());
}

TEST(ArgumentCursor, ReportsAMissingValue) {
    ArgumentCursor cursor({"--limit"});
    EXPECT_EQ(cursor.next(), "--limit");
    const auto value = cursor.value_for("--limit");
    ASSERT_FALSE(value.has_value());
    EXPECT_EQ(value.error().code, CommonError::InvalidArgument);
    EXPECT_EQ(value.error().message, "--limit requires a value.");
}

TEST(MainArguments, DropsTheProgramName) {
    std::string program = "tool";
    std::string first = "scan";
    std::string second = "日本語";
    std::array<char*, 4> argv = {program.data(), first.data(), second.data(), nullptr};
    const auto arguments = main_arguments(3, argv.data());
    ASSERT_TRUE(arguments.has_value());
#if defined(_WIN32)
    // Windows では argv
    // を使わず、テストの実行ファイル自身のコマンドラインから作り直す。中身は確かめない。
    SUCCEED();
#else
    EXPECT_EQ(*arguments, (std::vector<std::string>{"scan", "日本語"}));
#endif
}

TEST(MainArguments, HandlesAnEmptyCommandLine) {
    const auto arguments = main_arguments(0, nullptr);
    ASSERT_TRUE(arguments.has_value());
#if !defined(_WIN32)
    EXPECT_TRUE(arguments->empty());
#endif
}

TEST(EnvironmentVariable, ReadsExistingAndMissingVariables) {
    // PATH は Windows でも POSIX でも設定されている。
    const auto path = aiformat::common::environment_variable("PATH");
    ASSERT_TRUE(path.has_value());
    EXPECT_FALSE(path->empty());
    EXPECT_FALSE(aiformat::common::environment_variable("AIFORMAT_TEST_VARIABLE_THAT_IS_NOT_SET")
                     .has_value());
    EXPECT_FALSE(aiformat::common::environment_variable("").has_value());
}

} // namespace
