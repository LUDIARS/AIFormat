#include "aiformat/common/path_utf8.h"
#include "aiformat/common/process.h"
#include "aiformat/testing/temp_directory.h"
#include "test_environment.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <vector>

// 実行ファイル aiformat-repo-status を起動して、環境変数 LUDIARS_BASE の読み取り・終了コード・
// 標準出力・標準エラーを確かめる。処理の細かい場合分けは test_repo_status.cpp が本体を直接呼んで
// 確かめる。

namespace {

using aiformat::common::ProcessResult;
using aiformat::repo_status::testing::set_environment_variable;
using aiformat::repo_status::testing::unset_environment_variable;
using aiformat::testing::TempDirectory;

const std::string program = AIFORMAT_APPS_TEST_EXECUTABLE;
const std::string em_dash = "\xE2\x80\x94"; // —

[[nodiscard]] ProcessResult run_app(const std::vector<std::string>& arguments,
                                    const std::filesystem::path& working_directory) {
    const auto result = aiformat::common::run_process(
        program, arguments,
        aiformat::common::ProcessOptions{.working_directory =
                                             aiformat::common::path_to_utf8(working_directory)});
    EXPECT_TRUE(result.has_value()) << "cannot run aiformat-repo-status";
    return result ? *result : ProcessResult{.exit_code = -1};
}

// `.git` を持つがリポジトリではないディレクトリ。git が失敗するので、利用者の git 設定に
// よらず「ブランチ無し・変更無し」になる。
void make_broken_repository(const TempDirectory& directory, const std::string& name) {
    directory.make_directory(name);
    directory.write_file(name + "/.git", "not a gitfile\n");
}

TEST(RepoStatusCli, ReadsTheWorkspaceRootFromTheEnvironment) {
    const TempDirectory directory;
    make_broken_repository(directory, "ws/alpha");
    directory.make_directory("ws/not-a-repository");
    ASSERT_TRUE(set_environment_variable("LUDIARS_BASE", directory.utf8() + "/ws"));

    const ProcessResult plain = run_app({}, directory.path());
    EXPECT_EQ(plain.exit_code, 0);
    EXPECT_EQ(plain.standard_error, "");
    EXPECT_EQ(plain.standard_output, "\n  LUDIARS Repo Status " + em_dash +
                                         " 1 repos, 0 dirty, 1 clean\n\n"
                                         "  All repositories are clean.\n\n");

    const ProcessResult all = run_app({"--all"}, directory.path());
    EXPECT_EQ(all.exit_code, 0);
    EXPECT_EQ(all.standard_output,
              "\n  LUDIARS Repo Status " + em_dash +
                  " 1 repos, 0 dirty, 1 clean\n\n"
                  "  alpha                  \x1b[33m(detached)                    \x1b[0m "
                  "\x1b[32mclean\x1b[0m\n\n");
}

TEST(RepoStatusCli, PrintsJsonToStdout) {
    const TempDirectory directory;
    make_broken_repository(directory, "ws/alpha");
    ASSERT_TRUE(set_environment_variable("LUDIARS_BASE", directory.utf8() + "/ws"));

    const ProcessResult result = run_app({"--json"}, directory.path());
    EXPECT_EQ(result.exit_code, 0);
    EXPECT_EQ(result.standard_error, "");
    const std::string expected = R"json([
  {
    "name": "alpha",
    "branch": "(detached)",
    "modified": 0,
    "untracked": 0,
    "staged": 0,
    "ahead": 0,
    "behind": 0,
    "clean": true,
    "files": {
      "modified": [],
      "untracked": [],
      "staged": []
    }
  }
]
)json";
    EXPECT_EQ(result.standard_output, expected);
}

// 相対パスの LUDIARS_BASE は、プロセスの作業ディレクトリから解決する。
TEST(RepoStatusCli, ResolvesARelativeRootAgainstTheWorkingDirectory) {
    const TempDirectory directory;
    make_broken_repository(directory, "ws/alpha");
    make_broken_repository(directory, "ws/beta");
    ASSERT_TRUE(set_environment_variable("LUDIARS_BASE", "ws"));

    const ProcessResult result = run_app({}, directory.path());
    EXPECT_EQ(result.exit_code, 0);
    EXPECT_NE(result.standard_output.find(" 2 repos, 0 dirty, 2 clean\n"), std::string::npos);
}

TEST(RepoStatusCli, FailsWhenTheEnvironmentVariableIsUnset) {
    const TempDirectory directory;
    ASSERT_TRUE(unset_environment_variable("LUDIARS_BASE"));

    const ProcessResult result = run_app({"--json"}, directory.path());
    EXPECT_EQ(result.exit_code, 1);
    EXPECT_EQ(result.standard_output, "");
    EXPECT_EQ(result.standard_error, "Error: Workspace root is required. Set LUDIARS_BASE.\n");
}

TEST(RepoStatusCli, FailsWhenTheEnvironmentVariableIsBlank) {
    const TempDirectory directory;
    ASSERT_TRUE(set_environment_variable("LUDIARS_BASE", "   "));

    const ProcessResult result = run_app({}, directory.path());
    EXPECT_EQ(result.exit_code, 1);
    EXPECT_EQ(result.standard_output, "");
    EXPECT_EQ(result.standard_error, "Error: Workspace root is required. Set LUDIARS_BASE.\n");
}

TEST(RepoStatusCli, FailsWhenTheWorkspaceRootDoesNotExist) {
    const TempDirectory directory;
    const std::string missing = aiformat::common::path_to_utf8(directory.path() / "missing");
    ASSERT_TRUE(set_environment_variable("LUDIARS_BASE", missing));

    const ProcessResult result = run_app({}, directory.path());
    EXPECT_EQ(result.exit_code, 1);
    EXPECT_EQ(result.standard_output, "");
    EXPECT_EQ(result.standard_error, "Error: cannot read the workspace root: " + missing + "\n");
}

} // namespace
