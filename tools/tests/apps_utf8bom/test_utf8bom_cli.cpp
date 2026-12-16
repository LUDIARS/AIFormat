#include "aiformat/common/file_io.h"
#include "aiformat/common/path_utf8.h"
#include "aiformat/common/process.h"
#include "aiformat/testing/temp_directory.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

// 実行ファイル aiformat-utf8bom を起動して、引数・終了コード・標準出力・標準エラーを確かめる。
// 処理の細かい場合分けは test_utf8bom.cpp が本体を直接呼んで確かめる。

namespace {

using aiformat::common::ProcessResult;
using aiformat::testing::TempDirectory;

const std::string program = AIFORMAT_APPS_TEST_EXECUTABLE;
const std::string bom_bytes = "\xEF\xBB\xBF";
const std::string check_mark = "\xE2\x9C\x93"; // ✓

[[nodiscard]] ProcessResult run_app(const std::vector<std::string>& arguments,
                                    const std::filesystem::path& working_directory) {
    const auto result = aiformat::common::run_process(
        program, arguments,
        aiformat::common::ProcessOptions{.working_directory =
                                             aiformat::common::path_to_utf8(working_directory)});
    EXPECT_TRUE(result.has_value()) << "cannot run aiformat-utf8bom";
    return result ? *result : ProcessResult{.exit_code = -1};
}

[[nodiscard]] std::string read(const TempDirectory& directory, std::string_view relative) {
    const auto bytes =
        aiformat::common::read_file(directory.path() / aiformat::common::path_from_utf8(relative));
    EXPECT_TRUE(bytes.has_value()) << "cannot read " << relative;
    return bytes ? *bytes : std::string();
}

TEST(Utf8BomCli, ConvertsADirectoryAndPrintsTheSummaryToStdout) {
    const TempDirectory directory;
    directory.make_directory("tree/sub");
    directory.write_file("tree/a.cpp", "int main() {}\n");
    directory.write_file("tree/b.h", bom_bytes + "#pragma once\n");
    directory.write_file("tree/sub/c.txt", "not a target\n");
    const std::filesystem::path tree = directory.path() / "tree";

    const ProcessResult result = run_app({aiformat::common::path_to_utf8(tree)}, directory.path());
    EXPECT_EQ(result.exit_code, 0);
    EXPECT_EQ(result.standard_error, "");
    EXPECT_EQ(result.standard_output,
              "utf8bom: scanning " + aiformat::common::path_to_utf8(tree) +
                  "\n"
                  "  Extensions: .c, .cpp, .h, .hpp, .cc, .cxx, .hxx, .cs, .ts, .tsx, .js, .jsx, "
                  ".mjs, .mts, .rs, .py, .java\n"
                  "\n"
                  "  " +
                  check_mark +
                  " a.cpp\n"
                  "\n"
                  "--- Summary ---\n"
                  "  Scanned:   2\n"
                  "  Converted: 1\n"
                  "  Skipped:   1 (already BOM)\n");
    EXPECT_EQ(read(directory, "tree/a.cpp"), bom_bytes + "int main() {}\n");
    EXPECT_EQ(read(directory, "tree/b.h"), bom_bytes + "#pragma once\n");
    EXPECT_EQ(read(directory, "tree/sub/c.txt"), "not a target\n");
}

// 相対パスは、プロセスの作業ディレクトリから解決する。
TEST(Utf8BomCli, ResolvesARelativeDirectoryAgainstTheWorkingDirectory) {
    const TempDirectory directory;
    directory.make_directory("tree");
    directory.write_file("tree/a.py", "print(1)\n");
    const std::filesystem::path tree = directory.path() / "tree";

    const ProcessResult result = run_app({"tree", "--ext", "py"}, directory.path());
    EXPECT_EQ(result.exit_code, 0);
    EXPECT_TRUE(result.standard_output.starts_with(
        "utf8bom: scanning " + aiformat::common::path_to_utf8(tree) + "\n  Extensions: .py\n"));
    EXPECT_EQ(read(directory, "tree/a.py"), bom_bytes + "print(1)\n");
}

TEST(Utf8BomCli, DryRunChangesNothing) {
    const TempDirectory directory;
    directory.write_file("a.c", "a\n");

    const ProcessResult result = run_app({".", "--dry-run"}, directory.path());
    EXPECT_EQ(result.exit_code, 0);
    EXPECT_NE(result.standard_output.find("  Mode: dry-run (no changes)\n"), std::string::npos);
    EXPECT_NE(result.standard_output.find("a.c (needs BOM)\n"), std::string::npos);
    EXPECT_EQ(read(directory, "a.c"), "a\n");
}

TEST(Utf8BomCli, PrintsTheUsageToStderrAndExitsWithOneWithoutADirectory) {
    const TempDirectory directory;
    for (const std::vector<std::string>& arguments :
         {std::vector<std::string>{}, std::vector<std::string>{"--force"}}) {
        const ProcessResult result = run_app(arguments, directory.path());
        EXPECT_EQ(result.exit_code, 1);
        EXPECT_EQ(result.standard_output, "");
        EXPECT_EQ(result.standard_error,
                  "Usage: aiformat-utf8bom <directory> [--dry-run] [--force] [--ext .cpp,.h]\n");
    }
}

TEST(Utf8BomCli, ReportsAMissingDirectoryOnStderrAndExitsWithOne) {
    const TempDirectory directory;
    const std::string missing =
        aiformat::common::path_to_utf8(directory.path() / "missing-directory");

    const ProcessResult result = run_app({"missing-directory"}, directory.path());
    EXPECT_EQ(result.exit_code, 1);
    EXPECT_EQ(result.standard_output, "");
    EXPECT_EQ(result.standard_error, "Error: " + missing + " does not exist\n");
}

} // namespace
