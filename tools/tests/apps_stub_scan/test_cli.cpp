#include "aiformat/common/process.h"
#include "aiformat/testing/temp_directory.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace {

namespace common = aiformat::common;

class StubScanCli : public ::testing::Test {
protected:
    aiformat::testing::TempDirectory repo;

    void git(const std::vector<std::string>& args) const {
        const auto result = common::run_process("git", args, {.working_directory = repo.utf8()});
        ASSERT_TRUE(result);
        ASSERT_EQ(result->exit_code, 0) << result->standard_error;
    }

    void commit() const {
        git({"add", "."});
        git({"-c", "user.name=Test", "-c", "user.email=test@example.invalid", "commit", "-qm",
             "snapshot"});
    }

    void SetUp() override {
        git({"init", "-q"});
        repo.write_file("old file.cpp", "// TODO: existing\n// STUB\nint x;\n");
        commit();
    }

    [[nodiscard]] common::CommonExpected<common::ProcessResult> run(
        const std::vector<std::string>& args = {}) const {
        return common::run_process(AIFORMAT_APPS_TEST_EXECUTABLE, args,
                                   {.working_directory = repo.utf8()});
    }
};

TEST_F(StubScanCli, ExistingAndDeletedMarkersDoNotBlockSubmission) {
    repo.write_file("old file.cpp", "// TODO: existing\nint y;\n");
    const auto result = run();
    ASSERT_TRUE(result);
    EXPECT_EQ(result->exit_code, 0);
    EXPECT_TRUE(result->standard_output.empty());
    EXPECT_TRUE(result->standard_error.empty());
}

TEST_F(StubScanCli, ReportsStagedAndUnstagedAdditionsWithoutTheirContents) {
    repo.write_file("new.py", "def f():\n    raise NotImplementedError\n");
    git({"add", "new.py"});
    repo.write_file("old file.cpp", "// TODO: existing\n// STUB\n// FIXME: private\nint x;\n");
    const auto result = run();
    ASSERT_TRUE(result);
    EXPECT_EQ(result->exit_code, 1);
    EXPECT_EQ(result->standard_output, "new.py:2: STUB\nold file.cpp:3: FIXME\n");
    EXPECT_TRUE(result->standard_error.empty());
}

TEST_F(StubScanCli, IgnoresRenameAndBinaryAndCountsEmptyContext) {
    git({"config", "diff.suppressBlankEmpty", "true"});
    repo.write_file("lines", "a\n\nb\n");
    commit();
    git({"mv", "old file.cpp", "renamed.cpp"});
    repo.write_file("lines", "a\n\nb\n# TODO");
    repo.write_file("binary", std::string(1, '\0') + "// FIXME\n");
    git({"add", "binary"});
    const auto result = run();
    ASSERT_TRUE(result);
    EXPECT_EQ(result->exit_code, 1);
    EXPECT_EQ(result->standard_output, "lines:4: TODO\n");
}

TEST_F(StubScanCli, ExplicitBaseIncludesCommittedChanges) {
    repo.write_file("new.rs", "todo!()\n");
    commit();
    const auto clean = run();
    ASSERT_TRUE(clean);
    EXPECT_EQ(clean->exit_code, 0);
    const auto result = run({"--base", "HEAD~1"});
    ASSERT_TRUE(result);
    EXPECT_EQ(result->exit_code, 1);
    EXPECT_EQ(result->standard_output, "new.rs:1: STUB\n");
}

TEST_F(StubScanCli, RejectsBadArgumentsAndUnknownRevisions) {
    for (const auto& args : std::vector<std::vector<std::string>>{
             {"--base"}, {"--other"}, {"--base", "--stat"}, {"--base", "missing"}}) {
        const auto result = run(args);
        ASSERT_TRUE(result);
        EXPECT_EQ(result->exit_code, 2);
        EXPECT_TRUE(result->standard_output.empty());
        EXPECT_FALSE(result->standard_error.empty());
    }
}

} // namespace
