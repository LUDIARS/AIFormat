#include "aiformat/common/path_utf8.h"
#include "aiformat/leak_app_testing/fixtures.h"
#include "aiformat/leak_cli/console.h"
#include "aiformat/leak_cli/paths.h"
#include "aiformat/testing/temp_directory.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>

// leak checker の 3 つのアプリが共有する CLI の補助 (aiformat_leak_cli) のテスト。

namespace {

using aiformat::leak_app_testing::path_in;
using aiformat::leak_cli::base_name;
using aiformat::leak_cli::Console;
using aiformat::leak_cli::ConsoleCapture;
using aiformat::leak_cli::join_path;
using aiformat::leak_cli::path_exists;
using aiformat::leak_cli::resolve_path;
using aiformat::testing::TempDirectory;

[[nodiscard]] std::string current_directory() {
    return aiformat::common::path_to_utf8(std::filesystem::current_path());
}

TEST(LeakCliConsole, PrintAppendsANewlineToTheRightStream) {
    const ConsoleCapture capture;
    const Console console = capture.console();
    console.print("to stdout");
    console.print_error("to stderr");
    console.print("");
    console.print("日本語 line");
    EXPECT_EQ(capture.standard_output(), "to stdout\n\n日本語 line\n");
    EXPECT_EQ(capture.standard_error(), "to stderr\n");
}

TEST(LeakCliConsole, ConsoleOutlivesTheCaptureThatMadeIt) {
    const Console console = ConsoleCapture().console();
    console.print("still valid");
    console.print_error("still valid");
}

TEST(LeakCliConsole, EmptyWritersDiscardOutput) {
    const Console console{{}, {}};
    console.print("dropped");
    console.print_error("dropped");
}

// path.resolve と同じ: 絶対パスにし、`.`・`..`・重なった区切り・末尾の区切りを落とす。
TEST(LeakCliPaths, ResolvePathNormalizesLikeNode) {
    const TempDirectory root;
    const std::string base = root.utf8();
    const auto resolved = [](const std::string& path) {
        const auto result = resolve_path(path);
        EXPECT_TRUE(result.has_value());
        return result ? *result : std::string();
    };
    EXPECT_EQ(resolved(base), base);
    EXPECT_EQ(resolved(base + "/"), base);
    EXPECT_EQ(resolved(base + "///a//b/"), base + "/a/b");
    EXPECT_EQ(resolved(base + "/a/./b/../c"), base + "/a/c");
    EXPECT_EQ(resolved(base + "/missing/.."), base) << "存在しないパスも文字の上で畳む";
    EXPECT_EQ(resolved(base + "/日本語 ディレクトリ/"), base + "/日本語 ディレクトリ");
    EXPECT_EQ(resolved("/"), "/");
    EXPECT_EQ(resolved("/.."), "/");
    // 相対パスと空の文字列は、現在の作業ディレクトリが基準。
    EXPECT_EQ(resolved(""), current_directory());
    EXPECT_EQ(resolved("."), current_directory());
    EXPECT_EQ(resolved("relative/x/.."), current_directory() + "/relative");
}

TEST(LeakCliPaths, PathExistsFollowsSymbolicLinks) {
    const TempDirectory root;
    root.make_directory("directory");
    root.write_file("file.txt", "x");
    EXPECT_TRUE(path_exists(path_in(root, "directory")));
    EXPECT_TRUE(path_exists(path_in(root, "file.txt")));
    EXPECT_FALSE(path_exists(path_in(root, "missing")));
    EXPECT_FALSE(path_exists(path_in(root, "file.txt/child")));
    EXPECT_FALSE(path_exists(""));

    // 指す先の無いシンボリックリンクは「無い」(existsSync と同じ)。
    std::error_code error;
    std::filesystem::create_symlink(root.path() / "missing-target", root.path() / "dangling",
                                    error);
    if (!error) {
        EXPECT_FALSE(path_exists(path_in(root, "dangling")));
    }
}

TEST(LeakCliPaths, BaseNameAndJoinPath) {
    EXPECT_EQ(base_name("/a/b/repository"), "repository");
    EXPECT_EQ(base_name("/a/b/repository/"), "repository");
    EXPECT_EQ(base_name("repository"), "repository");
    EXPECT_EQ(base_name("/"), "");
    EXPECT_EQ(base_name(""), "");
    EXPECT_EQ(base_name("/a/日本語"), "日本語");
    EXPECT_EQ(join_path("/a/b", ".git"), "/a/b/.git");
    EXPECT_EQ(join_path("/a/b/", "file.json"), "/a/b/file.json");
}

TEST(LeakCliPaths, ExecutableDirectoryIsTheDirectoryOfTheTestProgram) {
    const auto directory = aiformat::leak_cli::executable_directory();
    ASSERT_TRUE(directory.has_value()) << directory.error().message;
    EXPECT_TRUE(std::filesystem::is_directory(aiformat::common::path_from_utf8(*directory)));
    // このテストの実行ファイル自身がそのディレクトリにある。
    bool found = false;
    for (const auto& entry :
         std::filesystem::directory_iterator(aiformat::common::path_from_utf8(*directory))) {
        if (entry.path().filename().string().starts_with("aiformat_test_apps_leak_scan_leak_cli"))
            found = true;
    }
    EXPECT_TRUE(found);
}

} // namespace
