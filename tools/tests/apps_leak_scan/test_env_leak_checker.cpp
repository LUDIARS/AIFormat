#include "aiformat/leak_app_testing/fixtures.h"
#include "aiformat/testing/temp_directory.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <vector>

// 移行元: scripts/env-leak-checker.test.mjs。各 TEST の上のコメントが元のテスト名。
// 元のテストと同じく、実行ファイルを子プロセスとして起動して確かめる。

namespace {

using aiformat::leak_app_testing::contains;
using aiformat::leak_app_testing::path_in;
using aiformat::leak_app_testing::ProgramResult;
using aiformat::leak_app_testing::run_program;
using aiformat::testing::TempDirectory;

const std::string leak_scan_program = AIFORMAT_APPS_TEST_EXECUTABLE;

// 元のテストの「.git を持つディレクトリに、登録語を含む README を置く」に当たる入力。
void write_repository(const TempDirectory& root, std::string_view readme) {
    root.make_directory("repository/.git");
    root.write_file("repository/README.md", readme);
    root.write_file("keywords.json",
                    R"({"keywords":[{"id":"engagement-1","value":"HiddenProject"}],)"
                    R"("ignore_patterns":[]})");
}

// "uses the ignored local config by default without dropping the command"
TEST(EnvLeakChecker, UsesTheIgnoredLocalConfigByDefaultWithoutDroppingTheCommand) {
    const TempDirectory root;
    const ProgramResult result = run_program(leak_scan_program, {"list"}, root.utf8());

    EXPECT_EQ(result.exit_code, 0);
    EXPECT_TRUE(contains(result.standard_output, "Keywords:"));
    EXPECT_FALSE(contains(result.standard_output, "Usage:"));
}

// "scan exits one for findings and redacts values and source content by default"
TEST(EnvLeakChecker, ScanExitsOneForFindingsAndRedactsValuesAndSourceContentByDefault) {
    const TempDirectory root;
    write_repository(root, "This line mentions HiddenProject and private details.\n");

    const ProgramResult result = run_program(
        leak_scan_program,
        {"scan", path_in(root, "repository"), "--config", path_in(root, "keywords.json")},
        root.utf8());

    EXPECT_EQ(result.exit_code, 1);
    // 元の式: /README\.md:1\s+\[engagement-1\]/
    EXPECT_TRUE(contains(result.standard_output, "README.md:1  [engagement-1]"))
        << result.standard_output;
    EXPECT_FALSE(contains(result.standard_output, "HiddenProject"));
    EXPECT_FALSE(contains(result.standard_output, "private details"));
    EXPECT_FALSE(contains(result.standard_error, "HiddenProject"));
}

// "show-content is an explicit opt-in"
TEST(EnvLeakChecker, ShowContentIsAnExplicitOptIn) {
    const TempDirectory root;
    write_repository(root, "HiddenProject reference\n");

    const ProgramResult result = run_program(leak_scan_program,
                                             {"scan", path_in(root, "repository"), "--config",
                                              path_in(root, "keywords.json"), "--show-content"},
                                             root.utf8());

    EXPECT_EQ(result.exit_code, 1);
    EXPECT_TRUE(contains(result.standard_output, "HiddenProject reference"));
}

// ここから下は元のテストに無い、実行ファイルとしての振る舞い。

// --config が無いときは、実行ファイルと同じディレクトリの env-leak-keywords.local.json を読む
// (Node 版はスクリプトと同じディレクトリの同じ名前のファイルを読む)。
TEST(EnvLeakCheckerProgram, ReadsTheDefaultKeywordFileNextToTheExecutable) {
    const TempDirectory root;
    const std::filesystem::path copied_program = root.path() / "aiformat-leak-scan-copy";
    std::filesystem::copy_file(aiformat::common::path_from_utf8(leak_scan_program), copied_program);
    root.write_file("env-leak-keywords.local.json",
                    R"({"keywords":[{"id":"engagement-1","value":"HiddenProject"}]})");
    root.make_directory("elsewhere");

    const ProgramResult result = run_program(aiformat::common::path_to_utf8(copied_program),
                                             {"list"}, path_in(root, "elsewhere"));

    EXPECT_EQ(result.exit_code, 0);
    EXPECT_EQ(result.standard_output, "Keywords: \n  - engagement-1\n");
    EXPECT_EQ(result.standard_error, "");
}

TEST(EnvLeakCheckerProgram, PrintsUsageAndExitsZeroWithoutACommand) {
    const TempDirectory root;
    const ProgramResult result = run_program(leak_scan_program, {}, root.utf8());

    EXPECT_EQ(result.exit_code, 0);
    EXPECT_EQ(result.standard_output,
              "Usage: aiformat-leak-scan <scan|list|add|remove> [args]\n"
              "  --config <path>   Read/write an ignored or external keyword file\n"
              "  --show-content    Explicitly include matching source lines\n"
              "  -v, --verbose     Show scan targets and timing\n");
    EXPECT_EQ(result.standard_error, "");
}

// GUI (serve) は C++ 版に無い。無いことが分かる文言で失敗する。
TEST(EnvLeakCheckerProgram, RejectsTheGuiModeThatWasNotPorted) {
    const TempDirectory root;
    const ProgramResult result =
        run_program(leak_scan_program, {"serve", "--port", "7700"}, root.utf8());

    EXPECT_EQ(result.exit_code, 2);
    EXPECT_EQ(result.standard_output, "");
    EXPECT_TRUE(contains(result.standard_error, "not available in the C++ version"))
        << result.standard_error;
}

// 語ファイルが壊れているときは、所見あり (1) ではなく失敗 (2) で終わり、値を出さない。
TEST(EnvLeakCheckerProgram, ExitsTwoWithoutLeakingValuesWhenTheKeywordFileIsBroken) {
    const TempDirectory root;
    root.make_directory("repository/.git");
    root.write_file("keywords.json", R"({"keywords":[{"id":"a","value":"HiddenProject"},)"
                                     R"({"id":"a","value":"OtherSecret"}]})");

    const ProgramResult result = run_program(
        leak_scan_program,
        {"scan", path_in(root, "repository"), "--config", path_in(root, "keywords.json")},
        root.utf8());

    EXPECT_EQ(result.exit_code, 2);
    EXPECT_EQ(result.standard_output, "");
    EXPECT_EQ(result.standard_error, "aiformat-leak-scan: Duplicate keyword id at index 1.\n");
}

} // namespace
