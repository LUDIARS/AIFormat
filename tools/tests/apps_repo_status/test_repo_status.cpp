#include "aiformat/common/path_utf8.h"
#include "aiformat/common/process.h"
#include "aiformat/repo_status/repo_status.h"
#include "aiformat/testing/temp_directory.h"
#include "test_environment.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

// aiformat-repo-status の本体 (apps/repo-status/repo_status.cpp) のテスト。
// 移行元の scripts/repo-status.mjs には自動テストが無いので、Node 版の挙動を読んで書いた。
// git を呼ぶ部分は、一時ディレクトリに作った本物の git リポジトリで確かめる。

namespace {

using aiformat::common::CommonError;
using aiformat::common::CommonExpected;
using aiformat::repo_status::AheadBehind;
using aiformat::repo_status::ChangedFiles;
using aiformat::repo_status::Console;
using aiformat::repo_status::Options;
using aiformat::repo_status::RepositoryStatus;
using aiformat::testing::TempDirectory;

using Names = std::vector<std::string>;

const std::string ansi_green = "\x1b[32m";
const std::string ansi_yellow = "\x1b[33m";
const std::string ansi_red = "\x1b[31m";
const std::string ansi_cyan = "\x1b[36m";
const std::string ansi_magenta = "\x1b[35m";
const std::string ansi_gray = "\x1b[90m";
const std::string ansi_reset = "\x1b[0m";
const std::string arrow_up = "\xE2\x86\x91";   // ↑
const std::string arrow_down = "\xE2\x86\x93"; // ↓
const std::string em_dash = "\xE2\x80\x94";    // —

[[nodiscard]] std::string spaces(std::size_t count) { return std::string(count, ' '); }

[[nodiscard]] std::string header(std::size_t repositories, std::size_t dirty, std::size_t clean) {
    return "\n  LUDIARS Repo Status " + em_dash + " " + std::to_string(repositories) + " repos, " +
           std::to_string(dirty) + " dirty, " + std::to_string(clean) + " clean\n\n";
}

[[nodiscard]] RepositoryStatus status(std::string name, std::string branch, ChangedFiles files = {},
                                      AheadBehind tracking = {}) {
    RepositoryStatus repository;
    repository.name = std::move(name);
    repository.branch = std::move(branch);
    repository.files = std::move(files);
    repository.tracking = tracking;
    return repository;
}

[[nodiscard]] Names numbered(std::string_view prefix, int count) {
    Names names;
    for (int index = 1; index <= count; ++index)
        names.push_back(std::string(prefix) + std::to_string(index));
    return names;
}

// ---------------------------------------------------------------- 引数

TEST(RepoStatusOptions, DefaultsAreAllOff) {
    const Options options = aiformat::repo_status::parse_options({});
    EXPECT_FALSE(options.show_all);
    EXPECT_FALSE(options.verbose);
    EXPECT_FALSE(options.json);
}

TEST(RepoStatusOptions, ReadsEachFlagInAnyOrder) {
    const Names arguments = {"--json", "-v", "--all"};
    const Options options = aiformat::repo_status::parse_options(arguments);
    EXPECT_TRUE(options.show_all);
    EXPECT_TRUE(options.verbose);
    EXPECT_TRUE(options.json);
}

TEST(RepoStatusOptions, VerboseHasALongForm) {
    const Names arguments = {"--verbose"};
    const Options options = aiformat::repo_status::parse_options(arguments);
    EXPECT_TRUE(options.verbose);
    EXPECT_FALSE(options.show_all);
    EXPECT_FALSE(options.json);
}

// Node 版は `includes` で探すだけなので、知らない引数・似た綴り・値は無視する。
TEST(RepoStatusOptions, IgnoresUnknownArguments) {
    const Names arguments = {"--ALL", "-a", "--verbosee", "-vv", "--json=1", "all", "", "--"};
    const Options options = aiformat::repo_status::parse_options(arguments);
    EXPECT_FALSE(options.show_all);
    EXPECT_FALSE(options.verbose);
    EXPECT_FALSE(options.json);
}

// ---------------------------------------------------------------- git の出力を読む

TEST(RepoStatusPorcelain, EmptyOutputHasNoChanges) {
    for (const std::string_view output : {"", "\n", "\n\n"}) {
        const ChangedFiles files = aiformat::repo_status::parse_porcelain_status(output);
        EXPECT_TRUE(files.staged.empty());
        EXPECT_TRUE(files.modified.empty());
        EXPECT_TRUE(files.untracked.empty());
    }
}

TEST(RepoStatusPorcelain, ClassifiesByTheTwoStatusColumns) {
    const ChangedFiles files = aiformat::repo_status::parse_porcelain_status(
        "A  added.txt\n"
        "M  staged.txt\n"
        " M unstaged.txt\n"
        " D deleted.txt\n"
        "D  removed.txt\n"
        "MM both.txt\n"
        "AM new-edited.txt\n"
        "UU conflict.txt\n"
        "?? untracked.txt\n");
    EXPECT_EQ(files.staged, (Names{"added.txt", "staged.txt", "removed.txt", "both.txt",
                                   "new-edited.txt", "conflict.txt"}));
    EXPECT_EQ(files.modified, (Names{"unstaged.txt", "deleted.txt", "both.txt", "new-edited.txt"}));
    EXPECT_EQ(files.untracked, (Names{"untracked.txt"}));
}

// Node 版は出力の全体を trim してから行に分けるので、1 行目の ` M a.txt` を `M a.txt` と読み、
// staged の `.txt` として数えていた。ここは git の列のとおりに読む (意図して直した違い)。
TEST(RepoStatusPorcelain, AFirstLineStartingWithASpaceIsAnUnstagedChange) {
    const ChangedFiles files = aiformat::repo_status::parse_porcelain_status(
        " M a.txt\n"
        "?? new.txt\n");
    EXPECT_TRUE(files.staged.empty());
    EXPECT_EQ(files.modified, (Names{"a.txt"}));
    EXPECT_EQ(files.untracked, (Names{"new.txt"}));
}

TEST(RepoStatusPorcelain, KeepsGitsPathNotationAsIs) {
    const ChangedFiles files = aiformat::repo_status::parse_porcelain_status(
        "R  old.txt -> new.txt\n"
        "?? \"has space.txt\"\n"
        "?? \"\\346\\227\\245.txt\"\n"
        "?? dir/\n"
        "?? trailing space \n");
    EXPECT_EQ(files.staged, (Names{"old.txt -> new.txt"}));
    EXPECT_EQ(files.untracked,
              (Names{"\"has space.txt\"", "\"\\346\\227\\245.txt\"", "dir/", "trailing space "}));
}

TEST(RepoStatusPorcelain, ReadsALastLineWithoutANewline) {
    const ChangedFiles files = aiformat::repo_status::parse_porcelain_status("M  a.txt\n?? b.txt");
    EXPECT_EQ(files.staged, (Names{"a.txt"}));
    EXPECT_EQ(files.untracked, (Names{"b.txt"}));
}

// git が出さない形の行 (短すぎる行、`!!`) の読み方は Node 版と同じ:
// 1 文字目が空白でも `?` でもなければ staged、パスは 4 文字目から (無ければ空)。
TEST(RepoStatusPorcelain, ReadsMalformedLinesLikeTheNodeVersion) {
    const ChangedFiles files = aiformat::repo_status::parse_porcelain_status(
        "M\n"
        "??\n"
        " D\n"
        "MMx\n"
        "!! ignored.txt\n"
        "\n"
        "  \n");
    EXPECT_EQ(files.staged, (Names{"", "", "ignored.txt"}));
    EXPECT_EQ(files.modified, (Names{"", ""}));
    EXPECT_EQ(files.untracked, (Names{""}));
}

TEST(RepoStatusAheadBehind, ReadsBehindThenAhead) {
    const AheadBehind counts = aiformat::repo_status::parse_ahead_behind("1\t2\n");
    EXPECT_EQ(counts.behind, 1U);
    EXPECT_EQ(counts.ahead, 2U);

    const AheadBehind spaced = aiformat::repo_status::parse_ahead_behind("  10   0  ");
    EXPECT_EQ(spaced.behind, 10U);
    EXPECT_EQ(spaced.ahead, 0U);
}

TEST(RepoStatusAheadBehind, IsZeroUnlessThereAreExactlyTwoParts) {
    for (const std::string_view output : {"", "\n", "   ", "1", "1 2 3", "1\t2\t3\n"}) {
        const AheadBehind counts = aiformat::repo_status::parse_ahead_behind(output);
        EXPECT_EQ(counts.behind, 0U) << output;
        EXPECT_EQ(counts.ahead, 0U) << output;
    }
}

// 数として読めない側だけを 0 にする (Node 版の `parseInt(x, 10) || 0` に当たる)。
// 10 進の数字だけを受け付ける。符号付きの数や、安全な整数の上限 (2^53 - 1) を超える数は 0 にする
// (Node 版の parseInt は `-1` や `12abc` も読むが、git はそういう出力をしない)。
TEST(RepoStatusAheadBehind, APartThatIsNotACountIsZero) {
    const AheadBehind words = aiformat::repo_status::parse_ahead_behind("x 7");
    EXPECT_EQ(words.behind, 0U);
    EXPECT_EQ(words.ahead, 7U);

    const AheadBehind negative = aiformat::repo_status::parse_ahead_behind("3 -1");
    EXPECT_EQ(negative.behind, 3U);
    EXPECT_EQ(negative.ahead, 0U);

    const AheadBehind limit =
        aiformat::repo_status::parse_ahead_behind("9007199254740991 9007199254740992");
    EXPECT_EQ(limit.behind, 9007199254740991U);
    EXPECT_EQ(limit.ahead, 0U);
}

// ---------------------------------------------------------------- 表示

TEST(RepoStatusRender, SaysAllCleanWhenNothingIsShown) {
    const std::vector<RepositoryStatus> none;
    EXPECT_EQ(aiformat::repo_status::render_text(none, Options{}),
              header(0, 0, 0) + "  All repositories are clean.\n\n");
    // --all でも、リポジトリが 1 つも無ければ同じ。
    EXPECT_EQ(aiformat::repo_status::render_text(none, Options{.show_all = true}),
              header(0, 0, 0) + "  All repositories are clean.\n\n");

    const std::vector<RepositoryStatus> clean = {status("alpha", "main"), status("beta", "dev")};
    EXPECT_EQ(aiformat::repo_status::render_text(clean, Options{.verbose = true}),
              header(2, 0, 2) + "  All repositories are clean.\n\n");
}

TEST(RepoStatusRender, ShowsOnlyDirtyRepositoriesByDefault) {
    const std::vector<RepositoryStatus> repositories = {
        status("dirty", "main", ChangedFiles{.modified = {"a.txt"}}), status("clean", "main")};
    EXPECT_EQ(aiformat::repo_status::render_text(repositories, Options{}),
              header(2, 1, 1) + "  dirty" + spaces(17) + " main" + spaces(26) + " " + ansi_yellow +
                  "M:1" + ansi_reset + "\n\n");
}

// 名前は 22 桁、ブランチは 30 桁に空白で揃える。main 以外のブランチは黄色。
TEST(RepoStatusRender, AllShowsCleanRepositoriesInGreen) {
    const std::vector<RepositoryStatus> repositories = {
        status("dirty", "main", ChangedFiles{.untracked = {"u.txt"}}),
        status("clean", "feature/x")};
    EXPECT_EQ(aiformat::repo_status::render_text(repositories, Options{.show_all = true}),
              header(2, 1, 1) + "  dirty" + spaces(17) + " main" + spaces(26) + " " + ansi_red +
                  "U:1" + ansi_reset + "\n" + "  clean" + spaces(17) + " " + ansi_yellow +
                  "feature/x" + spaces(21) + ansi_reset + " " + ansi_green + "clean" + ansi_reset +
                  "\n\n");
}

TEST(RepoStatusRender, ListsTheFlagsInAFixedOrder) {
    const std::vector<RepositoryStatus> repositories = {
        status("alpha", "main",
               ChangedFiles{.modified = {"m1", "m2"}, .untracked = {"u1"}, .staged = {"s1"}},
               AheadBehind{.ahead = 3, .behind = 4})};
    EXPECT_EQ(aiformat::repo_status::render_text(repositories, Options{}),
              header(1, 1, 0) + "  alpha" + spaces(17) + " main" + spaces(26) + " " + ansi_green +
                  "S:1" + ansi_reset + " " + ansi_yellow + "M:2" + ansi_reset + " " + ansi_red +
                  "U:1" + ansi_reset + " " + ansi_cyan + arrow_up + "3" + ansi_reset + " " +
                  ansi_magenta + arrow_down + "4" + ansi_reset + "\n\n");
}

// upstream との差だけでは「変更あり」にならない (Node 版と同じ)。差は表示もされない。
TEST(RepoStatusRender, AheadOrBehindAloneIsStillClean) {
    const std::vector<RepositoryStatus> repositories = {
        status("ahead", "main", {}, AheadBehind{.ahead = 2, .behind = 1})};
    EXPECT_TRUE(repositories[0].clean());
    EXPECT_EQ(aiformat::repo_status::render_text(repositories, Options{}),
              header(1, 0, 1) + "  All repositories are clean.\n\n");
    EXPECT_EQ(aiformat::repo_status::render_text(repositories, Options{.show_all = true}),
              header(1, 0, 1) + "  ahead" + spaces(17) + " main" + spaces(26) + " " + ansi_green +
                  "clean" + ansi_reset + "\n\n");
}

// 幅を超える名前は切らない。幅は UTF-16 の単位で数える (Node 版の padEnd と同じ)。
TEST(RepoStatusRender, PadsByUtf16UnitsAndNeverTruncates) {
    const std::string long_name = "a-very-long-repository-name-over-22";
    const std::string long_branch = "feature/some-long-branch-name-that-is-over-30";
    const std::string japanese = "日本語リポ";      // 5 単位
    const std::string emoji = "\xF0\x9F\x98\x80-x"; // U+1F600 は 2 単位なので、全部で 4 単位
    const std::vector<RepositoryStatus> repositories = {
        status(long_name, long_branch, ChangedFiles{.staged = {"s"}}),
        status(japanese, japanese, ChangedFiles{.staged = {"s"}}),
        status(emoji, "main", ChangedFiles{.staged = {"s"}})};
    const std::string flag = " " + ansi_green + "S:1" + ansi_reset + "\n";
    EXPECT_EQ(aiformat::repo_status::render_text(repositories, Options{}),
              header(3, 3, 0) + "  " + long_name + " " + ansi_yellow + long_branch + ansi_reset +
                  flag + "  " + japanese + spaces(17) + " " + ansi_yellow + japanese + spaces(25) +
                  ansi_reset + flag + "  " + emoji + spaces(18) + " main" + spaces(26) + flag +
                  "\n");
}

TEST(RepoStatusRender, VerboseListsFilesUnderEachDirtyRepository) {
    const std::vector<RepositoryStatus> repositories = {
        status("alpha", "main",
               ChangedFiles{.modified = {"m.txt"}, .untracked = {"u.txt"}, .staged = {"s.txt"}}),
        status("clean", "main")};
    const std::string line = "  alpha" + spaces(17) + " main" + spaces(26) + " " + ansi_green +
                             "S:1" + ansi_reset + " " + ansi_yellow + "M:1" + ansi_reset + " " +
                             ansi_red + "U:1" + ansi_reset + "\n";
    EXPECT_EQ(aiformat::repo_status::render_text(repositories,
                                                 Options{.show_all = true, .verbose = true}),
              header(2, 1, 1) + line + "    " + ansi_green + "+ s.txt" + ansi_reset + "\n" +
                  "    " + ansi_yellow + "~ m.txt" + ansi_reset + "\n" + "    " + ansi_red +
                  "? u.txt" + ansi_reset + "\n" + "  clean" + spaces(17) + " main" + spaces(26) +
                  " " + ansi_green + "clean" + ansi_reset + "\n\n");
}

// 種類ごとに 10 件まで表示し、残りは件数だけを出す。
TEST(RepoStatusRender, VerboseShowsAtMostTenFilesPerKind) {
    const std::vector<RepositoryStatus> repositories = {
        status("many", "main",
               ChangedFiles{.modified = numbered("m", 12),
                            .untracked = numbered("u", 10),
                            .staged = numbered("s", 11)})};
    const std::string text =
        aiformat::repo_status::render_text(repositories, Options{.verbose = true});
    EXPECT_NE(text.find(ansi_green + "+ s10" + ansi_reset + "\n"), std::string::npos);
    EXPECT_EQ(text.find("+ s11"), std::string::npos);
    EXPECT_NE(text.find(ansi_yellow + "~ m10" + ansi_reset + "\n"), std::string::npos);
    EXPECT_EQ(text.find("~ m11"), std::string::npos);
    EXPECT_NE(text.find(ansi_red + "? u10" + ansi_reset + "\n"), std::string::npos);
    // 33 件のうち 30 件を表示した。
    EXPECT_TRUE(text.ends_with("    " + ansi_gray + "... and 3 more" + ansi_reset + "\n\n"));
}

TEST(RepoStatusRender, VerboseDoesNotPrintTheRestLineAtExactlyTen) {
    const std::vector<RepositoryStatus> repositories = {
        status("ten", "main", ChangedFiles{.modified = numbered("m", 10)})};
    const std::string text =
        aiformat::repo_status::render_text(repositories, Options{.verbose = true});
    EXPECT_NE(text.find("~ m10"), std::string::npos);
    EXPECT_EQ(text.find("more"), std::string::npos);
}

TEST(RepoStatusRender, JsonOfNoRepositoriesIsAnEmptyArray) {
    const std::vector<RepositoryStatus> none;
    const CommonExpected<std::string> json = aiformat::repo_status::render_json(none);
    ASSERT_TRUE(json.has_value());
    EXPECT_EQ(*json, "[]\n");
}

// JSON.stringify(repos, null, 2) と同じ形とキーの順序。
TEST(RepoStatusRender, JsonMatchesTheNodeShape) {
    const std::vector<RepositoryStatus> repositories = {
        status("alpha", "main",
               ChangedFiles{
                   .modified = {"m1.txt", "m2.txt"}, .untracked = {"u.txt"}, .staged = {"s.txt"}},
               AheadBehind{.ahead = 3, .behind = 4}),
        status("日本語", "(detached)")};
    const CommonExpected<std::string> json = aiformat::repo_status::render_json(repositories);
    ASSERT_TRUE(json.has_value());
    const std::string expected = R"json([
  {
    "name": "alpha",
    "branch": "main",
    "modified": 2,
    "untracked": 1,
    "staged": 1,
    "ahead": 3,
    "behind": 4,
    "clean": false,
    "files": {
      "modified": [
        "m1.txt",
        "m2.txt"
      ],
      "untracked": [
        "u.txt"
      ],
      "staged": [
        "s.txt"
      ]
    }
  },
  {
    "name": "日本語",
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
    EXPECT_EQ(*json, expected);
}

TEST(RepoStatusRender, JsonEscapesQuotesBackslashesAndControlCharacters) {
    const std::vector<RepositoryStatus> repositories = {
        status("r", "main", ChangedFiles{.untracked = {"\"quote\\\".txt\"", "tab\there\x1f"}})};
    const CommonExpected<std::string> json = aiformat::repo_status::render_json(repositories);
    ASSERT_TRUE(json.has_value());
    EXPECT_NE(json->find(R"("\"quote\\\".txt\"")"), std::string::npos);
    EXPECT_NE(json->find(R"("tab\there\u001f")"), std::string::npos);
}

// ---------------------------------------------------------------- 本物の git で確かめる

class RepoStatusGit : public ::testing::Test {
protected:
    void SetUp() override {
        using aiformat::repo_status::testing::set_environment_variable;
        using aiformat::repo_status::testing::unset_environment_variable;
        // 利用者と system の git 設定、呼び出し元の git の環境変数から切り離す。
        root_.make_directory("home");
        root_.make_directory("ws");
        const std::string home = root_.utf8() + "/home";
        ASSERT_TRUE(set_environment_variable("HOME", home));
        ASSERT_TRUE(set_environment_variable("XDG_CONFIG_HOME", home));
        ASSERT_TRUE(set_environment_variable("GIT_CONFIG_NOSYSTEM", "1"));
        for (const char* name : {"GIT_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE", "GIT_CONFIG_GLOBAL"})
            ASSERT_TRUE(unset_environment_variable(name));
    }

    [[nodiscard]] std::filesystem::path workspace() const { return root_.path() / "ws"; }

    [[nodiscard]] std::filesystem::path repository_path(std::string_view name) const {
        return workspace() / aiformat::common::path_from_utf8(name);
    }

    // ワークスペースの中の repository で git を実行する。失敗したらテストを失敗にする。
    void git(std::string_view repository, const std::vector<std::string>& arguments) const {
        std::vector<std::string> full = {
            "-c", "user.name=AIFormat test", "-c", "user.email=test@example.invalid",
            "-c", "commit.gpgsign=false",    "-c", "advice.detachedHead=false"};
        full.insert(full.end(), arguments.begin(), arguments.end());
        const auto result = aiformat::common::run_process(
            "git", full,
            aiformat::common::ProcessOptions{
                .working_directory = aiformat::common::path_to_utf8(repository_path(repository))});
        ASSERT_TRUE(result.has_value()) << "cannot start git";
        ASSERT_EQ(result->exit_code, 0) << "git failed: " << result->standard_error;
    }

    void write(std::string_view repository, std::string_view file, std::string_view bytes) const {
        root_.write_file("ws/" + std::string(repository) + "/" + std::string(file), bytes);
    }

    // a.txt / b.txt / c.txt を 1 回コミットしたリポジトリを作る。
    void make_repository(std::string_view name, const std::string& branch = "main") const {
        root_.make_directory("ws/" + std::string(name));
        git(name, {"init", "-q", "-b", branch});
        write(name, "a.txt", "a\n");
        write(name, "b.txt", "b\n");
        write(name, "c.txt", "c\n");
        git(name, {"add", "."});
        git(name, {"commit", "-q", "-m", "init"});
    }

    [[nodiscard]] RepositoryStatus analyze(std::string_view name) const {
        return aiformat::repo_status::analyze_repository(repository_path(name));
    }

    [[nodiscard]] Names collected_names() const {
        const auto repositories = aiformat::repo_status::collect_repositories(workspace());
        EXPECT_TRUE(repositories.has_value());
        Names names;
        if (repositories)
            for (const RepositoryStatus& repository : *repositories)
                names.push_back(repository.name);
        return names;
    }

    // 実行の結果 (終了コードと、標準出力・標準エラーに書かれた文字列)。
    struct Outcome {
        int exit_code = -1;
        std::string out{};
        std::string err{};
    };

    [[nodiscard]] static Outcome run(const std::vector<std::string>& arguments,
                                     std::string_view configured_root) {
        Outcome outcome;
        const Console console{
            .out = [&outcome](std::string_view text) { outcome.out.append(text); },
            .err = [&outcome](std::string_view text) { outcome.err.append(text); }};
        const CommonExpected<int> exit_code =
            aiformat::repo_status::run(arguments, configured_root, console);
        EXPECT_TRUE(exit_code.has_value());
        if (exit_code) outcome.exit_code = *exit_code;
        return outcome;
    }

    TempDirectory root_;
};

TEST_F(RepoStatusGit, ACleanRepositoryOnMain) {
    make_repository("alpha");
    const RepositoryStatus repository = analyze("alpha");
    EXPECT_EQ(repository.name, "alpha");
    EXPECT_EQ(repository.branch, "main");
    EXPECT_TRUE(repository.clean());
    EXPECT_TRUE(repository.files.staged.empty());
    EXPECT_TRUE(repository.files.modified.empty());
    EXPECT_TRUE(repository.files.untracked.empty());
    EXPECT_EQ(repository.tracking.ahead, 0U);
    EXPECT_EQ(repository.tracking.behind, 0U);
}

// git の 1 行目が ` M a.txt` になる状態。Node 版はここを staged の `.txt` と数えていた。
TEST_F(RepoStatusGit, AnUnstagedChangeOnTheFirstLineIsModified) {
    make_repository("alpha");
    write("alpha", "a.txt", "changed\n");
    write("alpha", "new.txt", "new\n");
    const RepositoryStatus repository = analyze("alpha");
    EXPECT_FALSE(repository.clean());
    EXPECT_TRUE(repository.files.staged.empty());
    EXPECT_EQ(repository.files.modified, (Names{"a.txt"}));
    EXPECT_EQ(repository.files.untracked, (Names{"new.txt"}));
}

TEST_F(RepoStatusGit, ClassifiesStagedUnstagedDeletedAndUntracked) {
    make_repository("alpha");
    write("alpha", "0new.txt", "new\n");
    git("alpha", {"add", "0new.txt"});
    write("alpha", "a.txt", "changed\n");
    ASSERT_TRUE(std::filesystem::remove(repository_path("alpha") / "b.txt"));
    write("alpha", "c.txt", "staged\n");
    git("alpha", {"add", "c.txt"});
    write("alpha", "c.txt", "staged and changed again\n");
    write("alpha", "untracked.txt", "u\n");

    const RepositoryStatus repository = analyze("alpha");
    EXPECT_EQ(repository.files.staged, (Names{"0new.txt", "c.txt"}));
    EXPECT_EQ(repository.files.modified, (Names{"a.txt", "b.txt", "c.txt"}));
    EXPECT_EQ(repository.files.untracked, (Names{"untracked.txt"}));
}

// パスは git の表記のまま (rename は `old -> new`、空白や非 ASCII を含む名前は引用符付き)。
TEST_F(RepoStatusGit, KeepsGitsNotationForRenamesAndQuotedPaths) {
    make_repository("alpha");
    git("alpha", {"mv", "a.txt", "renamed.txt"});
    write("alpha", "has space.txt", "u\n");
    write("alpha", "日本語.txt", "u\n");

    const RepositoryStatus repository = analyze("alpha");
    EXPECT_EQ(repository.files.staged, (Names{"a.txt -> renamed.txt"}));
    EXPECT_EQ(
        repository.files.untracked,
        (Names{"\"has space.txt\"", "\"\\346\\227\\245\\346\\234\\254\\350\\252\\236.txt\""}));
}

TEST_F(RepoStatusGit, ADetachedHeadHasNoBranchName) {
    make_repository("alpha");
    git("alpha", {"checkout", "-q", "--detach"});
    EXPECT_EQ(analyze("alpha").branch, "(detached)");
}

TEST_F(RepoStatusGit, ReportsTheCurrentBranchName) {
    make_repository("alpha", "feature/日本語-branch");
    EXPECT_EQ(analyze("alpha").branch, "feature/日本語-branch");
}

TEST_F(RepoStatusGit, ARepositoryWithoutCommitsStillHasABranch) {
    root_.make_directory("ws/unborn");
    git("unborn", {"init", "-q", "-b", "main"});
    write("unborn", "first.txt", "first\n");
    const RepositoryStatus repository = analyze("unborn");
    EXPECT_EQ(repository.branch, "main");
    EXPECT_EQ(repository.files.untracked, (Names{"first.txt"}));
}

// upstream に無いコミットが 2 つ (ahead)、手元に無いコミットが 1 つ (behind)。
TEST_F(RepoStatusGit, CountsCommitsAheadOfAndBehindTheUpstream) {
    make_repository("alpha");
    git("alpha", {"remote", "add", "origin", "https://example.invalid/alpha.git"});
    // upstream の側にだけあるコミットを side に作り、remote-tracking
    // ブランチがそれを指すようにする。
    git("alpha", {"checkout", "-q", "-b", "side"});
    write("alpha", "remote.txt", "remote\n");
    git("alpha", {"add", "."});
    git("alpha", {"commit", "-q", "-m", "remote only"});
    git("alpha", {"update-ref", "refs/remotes/origin/main", "side"});
    git("alpha", {"checkout", "-q", "main"});
    git("alpha", {"branch", "-q", "--set-upstream-to=origin/main"});
    for (const std::string_view file : {"local1.txt", "local2.txt"}) {
        write("alpha", file, "local\n");
        git("alpha", {"add", "."});
        git("alpha", {"commit", "-q", "-m", "local"});
    }

    const RepositoryStatus repository = analyze("alpha");
    EXPECT_EQ(repository.branch, "main");
    EXPECT_EQ(repository.tracking.ahead, 2U);
    EXPECT_EQ(repository.tracking.behind, 1U);
    EXPECT_TRUE(repository.clean());
}

TEST_F(RepoStatusGit, ABranchWithoutAnUpstreamHasNoDifference) {
    make_repository("alpha");
    write("alpha", "local.txt", "local\n");
    git("alpha", {"add", "."});
    git("alpha", {"commit", "-q", "-m", "local"});
    const RepositoryStatus repository = analyze("alpha");
    EXPECT_EQ(repository.tracking.ahead, 0U);
    EXPECT_EQ(repository.tracking.behind, 0U);
}

// `.git` はあるが git が失敗するディレクトリは、Node 版と同じく「ブランチ無し・変更無し」になる。
TEST_F(RepoStatusGit, ADirectoryWhereGitFailsIsDetachedAndClean) {
    root_.make_directory("ws/broken");
    root_.write_file("ws/broken/.git", "not a gitfile\n");
    const RepositoryStatus repository = analyze("broken");
    EXPECT_EQ(repository.name, "broken");
    EXPECT_EQ(repository.branch, "(detached)");
    EXPECT_TRUE(repository.clean());
}

TEST_F(RepoStatusGit, CollectsOnlyDirectoriesThatHaveAGitEntry) {
    make_repository("repo");
    make_repository(".hidden-repo");
    root_.make_directory("ws/plain/nested");
    root_.write_file("ws/file.txt", "a file at the top\n");
    root_.make_directory("ws/gitfile");
    root_.write_file("ws/gitfile/.git", "not a gitfile\n");
    EXPECT_EQ(collected_names(), (Names{".hidden-repo", "gitfile", "repo"}));
}

// 変更のあるものが先。その中は localeCompare の順 (記号 < 数字 <
// 英字で、大文字小文字は区別しない)。 バイト列の順なら `1num` < `Alpha` < `Mm-dirty` < `_under` <
// `alpha2` < `beta` < `zz-dirty` になる。
TEST_F(RepoStatusGit, SortsDirtyRepositoriesFirstThenByName) {
    for (const std::string_view name :
         {"beta", "Alpha", "alpha2", "_under", "1num", "zz-dirty", "Mm-dirty"})
        make_repository(name);
    write("zz-dirty", "new.txt", "u\n");
    write("Mm-dirty", "a.txt", "changed\n");
    EXPECT_EQ(collected_names(),
              (Names{"Mm-dirty", "zz-dirty", "_under", "1num", "Alpha", "alpha2", "beta"}));
}

// ディレクトリを指すシンボリックリンクは辿る (Node 版の statSync と同じ)。
TEST_F(RepoStatusGit, FollowsASymbolicLinkToARepository) {
    make_repository("real");
    std::error_code error;
    std::filesystem::create_directory_symlink(repository_path("real"), repository_path("link"),
                                              error);
    if (error) GTEST_SKIP() << "cannot create a symbolic link on this platform";
    std::filesystem::create_directory_symlink(repository_path("nowhere"),
                                              repository_path("broken-link"), error);
    EXPECT_EQ(collected_names(), (Names{"link", "real"}));
}

TEST_F(RepoStatusGit, AnEmptyWorkspaceHasNoRepositories) {
    const auto repositories = aiformat::repo_status::collect_repositories(workspace());
    ASSERT_TRUE(repositories.has_value());
    EXPECT_TRUE(repositories->empty());
}

TEST_F(RepoStatusGit, FailsWhenTheWorkspaceRootCannotBeRead) {
    const auto missing = aiformat::repo_status::collect_repositories(workspace() / "missing");
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().code, CommonError::FileReadFailed);

    root_.write_file("ws/file.txt", "a file\n");
    const auto file = aiformat::repo_status::collect_repositories(workspace() / "file.txt");
    ASSERT_FALSE(file.has_value());
    EXPECT_EQ(file.error().code, CommonError::FileReadFailed);
}

// ---------------------------------------------------------------- run

TEST_F(RepoStatusGit, RunPrintsTheTableToStdout) {
    make_repository("clean-one");
    make_repository("dirty-one", "dev");
    write("dirty-one", "a.txt", "changed\n");
    write("dirty-one", "staged.txt", "s\n");
    git("dirty-one", {"add", "staged.txt"});
    const std::string root = aiformat::common::path_to_utf8(workspace());
    const std::string dirty_line = "  dirty-one" + spaces(13) + " " + ansi_yellow + "dev" +
                                   spaces(27) + ansi_reset + " " + ansi_green + "S:1" + ansi_reset +
                                   " " + ansi_yellow + "M:1" + ansi_reset + "\n";

    const Outcome plain = run({}, root);
    EXPECT_EQ(plain.exit_code, 0);
    EXPECT_EQ(plain.err, "");
    EXPECT_EQ(plain.out, header(2, 1, 1) + dirty_line + "\n");

    const Outcome all = run({"--all", "-v"}, root);
    EXPECT_EQ(all.exit_code, 0);
    EXPECT_EQ(all.out, header(2, 1, 1) + dirty_line + "    " + ansi_green + "+ staged.txt" +
                           ansi_reset + "\n" + "    " + ansi_yellow + "~ a.txt" + ansi_reset +
                           "\n" + "  clean-one" + spaces(13) + " main" + spaces(26) + " " +
                           ansi_green + "clean" + ansi_reset + "\n\n");
}

// --json はほかの指定より優先し、変更の無いリポジトリも含めて全部を出す。
TEST_F(RepoStatusGit, RunPrintsJsonForEveryRepository) {
    make_repository("clean-one");
    make_repository("dirty-one");
    write("dirty-one", "new.txt", "u\n");

    const Outcome outcome = run({"-v", "--json"}, aiformat::common::path_to_utf8(workspace()));
    EXPECT_EQ(outcome.exit_code, 0);
    EXPECT_EQ(outcome.err, "");
    const std::string expected = R"json([
  {
    "name": "dirty-one",
    "branch": "main",
    "modified": 0,
    "untracked": 1,
    "staged": 0,
    "ahead": 0,
    "behind": 0,
    "clean": false,
    "files": {
      "modified": [],
      "untracked": [
        "new.txt"
      ],
      "staged": []
    }
  },
  {
    "name": "clean-one",
    "branch": "main",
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
    EXPECT_EQ(outcome.out, expected);
}

// ルートの前後の空白は落とし、`.` と `..` と末尾の区切りは畳む (Node 版の trim と path.resolve)。
TEST_F(RepoStatusGit, RunTrimsAndNormalizesTheConfiguredRoot) {
    make_repository("alpha");
    const std::string root = aiformat::common::path_to_utf8(workspace());
    const std::string expected = header(1, 0, 1) + "  All repositories are clean.\n\n";
    EXPECT_EQ(run({}, "  " + root + " \t\n").out, expected);
    EXPECT_EQ(run({}, root + "/alpha/..//").out, expected);
    EXPECT_EQ(run({"--unknown", "extra"}, root).out, expected);
}

TEST_F(RepoStatusGit, RunFailsWithoutAWorkspaceRoot) {
    for (const std::string_view configured : {"", " ", " \t\r\n"}) {
        const Outcome outcome = run({"--json"}, configured);
        EXPECT_EQ(outcome.exit_code, 1);
        EXPECT_EQ(outcome.out, "");
        EXPECT_EQ(outcome.err, "Error: Workspace root is required. Set LUDIARS_BASE.\n");
    }
}

TEST_F(RepoStatusGit, RunFailsWhenTheWorkspaceRootCannotBeRead) {
    const std::string missing = aiformat::common::path_to_utf8(workspace() / "missing");
    const Outcome outcome = run({"--json"}, missing);
    EXPECT_EQ(outcome.exit_code, 1);
    EXPECT_EQ(outcome.out, "");
    EXPECT_EQ(outcome.err, "Error: cannot read the workspace root: " + missing + "\n");
}

} // namespace
