#include "aiformat/leak_app_testing/fixtures.h"
#include "aiformat/testing/temp_directory.h"

#include <gtest/gtest.h>

#include <string>

// aiformat-public-history-audit の実行ファイルを起動して確かめる。gh
// を呼ぶところまで進む入力は使わない (実際の GitHub へ接続しないため)。監査の中身は test_cli.cpp
// が偽の gh で確かめる。

namespace {

using aiformat::leak_app_testing::contains;
using aiformat::leak_app_testing::ProgramResult;
using aiformat::leak_app_testing::run_program;
using aiformat::testing::TempDirectory;

const std::string history_program = AIFORMAT_APPS_TEST_EXECUTABLE;

TEST(PublicHistoryAuditProgram, HelpPrintsUsageAndExitsZero) {
    const TempDirectory root;
    for (const char* flag : {"--help", "-h"}) {
        const ProgramResult result = run_program(history_program, {flag}, root.utf8());
        EXPECT_EQ(result.exit_code, 0);
        EXPECT_TRUE(result.standard_output.starts_with(
            "Usage:\n  aiformat-public-history-audit --org <organization>"));
        EXPECT_TRUE(result.standard_output.ends_with("message text are never included.\n"));
        EXPECT_EQ(result.standard_error, "");
    }
}

TEST(PublicHistoryAuditProgram, ArgumentErrorsExitTwoWithTheMessageAndUsage) {
    const TempDirectory root;
    root.write_file("keywords.json", "{}");

    const ProgramResult none = run_program(history_program, {}, root.utf8());
    EXPECT_EQ(none.exit_code, 2);
    EXPECT_EQ(none.standard_output, "");
    EXPECT_TRUE(none.standard_error.starts_with(
        "Error: At least one --org is required.\n\nUsage:\n  aiformat-public-history-audit "));

    const ProgramResult missing = run_program(
        history_program,
        {"--org", "Example", "--workspace", "does-not-exist", "--keywords-file", "keywords.json"},
        root.utf8());
    EXPECT_EQ(missing.exit_code, 2);
    EXPECT_TRUE(missing.standard_error.starts_with("Error: "));
    EXPECT_FALSE(contains(missing.standard_error, "does-not-exist"));

    const ProgramResult bad_limit = run_program(history_program, {"--limit", "many"}, root.utf8());
    EXPECT_EQ(bad_limit.exit_code, 2);
    EXPECT_TRUE(
        bad_limit.standard_error.starts_with("Error: --limit must be a non-negative integer.\n"));
}

} // namespace
