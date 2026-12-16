#include "aiformat/leak_app_testing/fixtures.h"
#include "aiformat/testing/temp_directory.h"

#include <gtest/gtest.h>

#include <string>

// aiformat-public-leak-audit の実行ファイルを起動して確かめる。gh を呼ぶところまで進む入力は
// 使わない (実際の GitHub へ接続しないため)。監査の中身は test_run_audit.cpp が偽の gh で確かめる。

namespace {

using aiformat::leak_app_testing::contains;
using aiformat::leak_app_testing::ProgramResult;
using aiformat::leak_app_testing::run_program;
using aiformat::testing::TempDirectory;

const std::string audit_program = AIFORMAT_APPS_TEST_EXECUTABLE;

TEST(PublicLeakAuditProgram, HelpPrintsUsageAndExitsZero) {
    const TempDirectory root;
    for (const char* flag : {"--help", "-h"}) {
        const ProgramResult result = run_program(audit_program, {flag}, root.utf8());
        EXPECT_EQ(result.exit_code, 0);
        EXPECT_TRUE(result.standard_output.starts_with(
            "Usage:\n  aiformat-public-leak-audit --org <organization>"));
        EXPECT_TRUE(result.standard_output.ends_with("wikis are not scanned.\n"));
        EXPECT_EQ(result.standard_error, "");
    }
}

TEST(PublicLeakAuditProgram, ArgumentErrorsExitTwoWithOneLine) {
    const TempDirectory root;
    const ProgramResult none = run_program(audit_program, {}, root.utf8());
    EXPECT_EQ(none.exit_code, 2);
    EXPECT_EQ(none.standard_output, "");
    EXPECT_EQ(none.standard_error, "aiformat-public-leak-audit: At least one --org is required.\n");

    const ProgramResult no_workspace =
        run_program(audit_program, {"--org", "Example"}, root.utf8());
    EXPECT_EQ(no_workspace.exit_code, 2);
    EXPECT_EQ(no_workspace.standard_error,
              "aiformat-public-leak-audit: --workspace is required; repositories are never "
              "cloned or downloaded.\n");

    const ProgramResult missing = run_program(
        audit_program, {"--org", "Example", "--workspace", "does-not-exist"}, root.utf8());
    EXPECT_EQ(missing.exit_code, 2);
    EXPECT_EQ(missing.standard_error,
              "aiformat-public-leak-audit: The supplied --workspace path does not exist.\n");
    EXPECT_FALSE(contains(missing.standard_error, "does-not-exist"));
}

} // namespace
