#include "aiformat/common/path_utf8.h"
#include "aiformat/common/process.h"
#include "aiformat/testing/temp_directory.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

// run_process の契約 (shell を介さない、引数は配列のまま、終了コード・stdout・stderr を返す、
// タイムアウトと起動失敗を区別する) を、ふるまいの分かっている子プロセス (testing/process_probe)
// で確かめる。

namespace {

using aiformat::common::CommonError;
using aiformat::common::ProcessOptions;
using aiformat::common::run_process;
using aiformat::testing::TempDirectory;

const std::string probe_program = AIFORMAT_COMMON_TEST_PROCESS_PROBE;

[[nodiscard]] ProcessOptions options_in(const TempDirectory& directory) {
    return ProcessOptions{.working_directory = directory.utf8()};
}

TEST(RunProcess, ReturnsExitCodeStdoutAndStderr) {
    const TempDirectory directory;
    const std::vector<std::string> arguments = {"fail", "3", "problem text"};
    const auto result = run_process(probe_program, arguments, options_in(directory));
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->exit_code, 3);
    EXPECT_EQ(result->standard_output, "");
    EXPECT_EQ(result->standard_error, "problem text");
}

// shell を介さないので、shell が解釈する文字も 1 つの引数としてそのまま届く。
TEST(RunProcess, PassesArgumentsWithoutShellInterpretation) {
    const TempDirectory directory;
    const std::vector<std::string> arguments = {
        "args",       "a b",         "$(echo injected)", "; exit 9",     "*",       "",
        "\"quoted\"", "back\\slash", "日本語",           "--flag=value", "'single'"};
    const auto result = run_process(probe_program, arguments, options_in(directory));
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->exit_code, 0);
    EXPECT_EQ(result->standard_output,
              "a b\n$(echo injected)\n; exit "
              "9\n*\n\n\"quoted\"\nback\\slash\n日本語\n--flag=value\n'single'\n");
}

TEST(RunProcess, RunsInTheGivenWorkingDirectory) {
    const TempDirectory directory;
    directory.make_directory("作業 ディレクトリ");
    const std::filesystem::path working =
        directory.path() / aiformat::common::path_from_utf8("作業 ディレクトリ");
    const std::vector<std::string> arguments = {"cwd"};
    const auto result =
        run_process(probe_program, arguments,
                    ProcessOptions{.working_directory = aiformat::common::path_to_utf8(working)});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->exit_code, 0);
    EXPECT_TRUE(std::filesystem::equivalent(
        aiformat::common::path_from_utf8(result->standard_output), working));
}

TEST(RunProcess, GivesTheChildAnEmptyStdin) {
    const TempDirectory directory;
    const std::vector<std::string> arguments = {"stdin"};
    const auto result = run_process(probe_program, arguments, options_in(directory));
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->standard_output, "0");
}

// 片方のパイプが詰まっても止まらないこと (両方を同時に読む)。
TEST(RunProcess, ReadsLargeOutputOnBothStreams) {
    const TempDirectory directory;
    const std::vector<std::string> arguments = {"spam", "1000000"};
    const auto result = run_process(probe_program, arguments, options_in(directory));
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->standard_output.size(), 1000000U);
    EXPECT_EQ(result->standard_error.size(), 1000000U);
    EXPECT_EQ(result->standard_output.find_first_not_of('o'), std::string::npos);
    EXPECT_EQ(result->standard_error.find_first_not_of('e'), std::string::npos);
}

TEST(RunProcess, ReportsAStartFailureForAMissingProgram) {
    const TempDirectory directory;
    const auto result =
        run_process("aiformat-program-that-does-not-exist", {}, options_in(directory));
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, CommonError::ProcessStartFailed);
}

TEST(RunProcess, ReportsAStartFailureForAMissingWorkingDirectory) {
    const TempDirectory directory;
    const std::vector<std::string> arguments = {"exit", "0"};
    const auto result =
        run_process(probe_program, arguments,
                    ProcessOptions{.working_directory = directory.utf8() + "/missing"});
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, CommonError::ProcessStartFailed);
}

TEST(RunProcess, StopsTheChildOnTimeout) {
    const TempDirectory directory;
    const std::vector<std::string> arguments = {"sleep", "30000"};
    ProcessOptions options = options_in(directory);
    options.timeout = std::chrono::milliseconds{200};
    const auto started = std::chrono::steady_clock::now();
    const auto result = run_process(probe_program, arguments, options);
    const auto elapsed = std::chrono::steady_clock::now() - started;
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, CommonError::ProcessTimedOut);
    EXPECT_LT(elapsed, std::chrono::seconds{10});
}

TEST(RunProcess, StopsTheChildWhenOutputExceedsTheLimit) {
    const TempDirectory directory;
    const std::vector<std::string> arguments = {"spam", "5000000"};
    ProcessOptions options = options_in(directory);
    options.max_output_bytes = 100000;
    const auto result = run_process(probe_program, arguments, options);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, CommonError::ProcessOutputLimitExceeded);
}

TEST(RunProcess, RejectsInvalidArguments) {
    const TempDirectory directory;
    EXPECT_EQ(run_process("", {}, options_in(directory)).error().code,
              CommonError::InvalidArgument);
    EXPECT_EQ(run_process(probe_program, {}, ProcessOptions{}).error().code,
              CommonError::InvalidArgument);
    const std::vector<std::string> with_nul = {std::string("a\0b", 3)};
    EXPECT_EQ(run_process(probe_program, with_nul, options_in(directory)).error().code,
              CommonError::InvalidArgument);
}

TEST(RunProcess, RunsManyTimesWithoutLeakingDescriptors) {
    const TempDirectory directory;
    const std::vector<std::string> arguments = {"exit", "0"};
    for (int round = 0; round < 300; ++round) {
        const auto result = run_process(probe_program, arguments, options_in(directory));
        ASSERT_TRUE(result.has_value()) << "round " << round;
        ASSERT_EQ(result->exit_code, 0);
    }
}

} // namespace
