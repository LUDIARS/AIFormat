#include "aiformat/common/process.h"
#include "aiformat/testing/temp_directory.h"

#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
namespace common = aiformat::common;

class StubScanCli : public ::testing::Test {
protected:
    aiformat::testing::TempDirectory directory;

    common::ProcessResult execute(std::string_view program,
                                  const std::vector<std::string>& args) const {
        auto result = common::run_process(
            program, args, common::ProcessOptions{.working_directory = directory.utf8()});
        EXPECT_TRUE(result);
        return result ? std::move(*result) : common::ProcessResult{.exit_code = -1};
    }

    void commit() const {
        ASSERT_EQ(execute("git", {"add", "."}).exit_code, 0);
        ASSERT_EQ(execute("git", {"-c", "user.name=Test", "-c", "user.email=test@example.org",
                                  "commit", "--no-gpg-sign", "-m", "sample"})
                      .exit_code,
                  0);
    }

    void SetUp() override {
        ASSERT_EQ(execute("git", {"init", "-q"}).exit_code, 0);
        directory.write_file("a.cpp",
                             "// TODO existing\nint a;\n// FIXME removed\n"); // stub-scan: ignore
        commit();
    }
};

TEST_F(StubScanCli, IgnoresExistingAndRemovedMarkers) {
    directory.write_file("a.cpp", "// TODO existing\nint b;\n"); // stub-scan: ignore
    const auto result = execute(AIFORMAT_STUB_EXECUTABLE, {});
    EXPECT_EQ(result.exit_code, 0);
    EXPECT_TRUE(result.standard_output.empty());
    EXPECT_TRUE(result.standard_error.empty());
}

TEST_F(StubScanCli, ReportsStagedAndUnstagedAdditionsAndHonoursBase) {
    directory.write_file("new file.ts", "let x = 1;\n// STUB sample"); // stub-scan: ignore
    ASSERT_EQ(execute("git", {"add", "new file.ts"}).exit_code, 0);
    directory.write_file("a.cpp",
                         "// TODO existing\nint a; // FIXME sample\n"); // stub-scan: ignore
    const auto result = execute(AIFORMAT_STUB_EXECUTABLE, {});
    EXPECT_EQ(result.exit_code, 1);
    EXPECT_EQ(result.standard_output, "a.cpp:2: FIXME\nnew file.ts:2: STUB\n");
    EXPECT_TRUE(result.standard_error.empty());
    commit();
    EXPECT_EQ(execute(AIFORMAT_STUB_EXECUTABLE, {}).exit_code, 0);
    const auto previous = execute(AIFORMAT_STUB_EXECUTABLE, {"--base", "HEAD~1"});
    EXPECT_EQ(previous.exit_code, 1);
    EXPECT_EQ(previous.standard_output, result.standard_output);
}

TEST_F(StubScanCli, SkipsRenameBinaryAndSuppressedLines) {
    ASSERT_EQ(execute("git", {"mv", "a.cpp", "renamed.cpp"}).exit_code, 0);
    directory.write_file("example.py", "# TODO sample # stub-scan: ignore\n"); // stub-scan: ignore
    directory.write_file("binary.cpp", std::string(1, '\0') + "// TODO\n");    // stub-scan: ignore
    ASSERT_EQ(execute("git", {"add", "."}).exit_code, 0);
    const auto result = execute(AIFORMAT_STUB_EXECUTABLE, {});
    EXPECT_EQ(result.exit_code, 0);
    EXPECT_TRUE(result.standard_output.empty());
    EXPECT_TRUE(result.standard_error.empty());
}

TEST_F(StubScanCli, RejectsBadArgumentsAndUnknownRevision) {
    for (const std::vector<std::string>& args : std::vector<std::vector<std::string>>{
             {"--other"}, {"--base"}, {"--base", "--help"}, {"--base", "missing"}}) {
        const auto result = execute(AIFORMAT_STUB_EXECUTABLE, args);
        EXPECT_EQ(result.exit_code, 2);
        EXPECT_TRUE(result.standard_output.empty());
        EXPECT_FALSE(result.standard_error.empty());
    }
}
} // namespace
