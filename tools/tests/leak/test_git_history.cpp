#include "aiformat/common/process.h"
#include "aiformat/common/text.h"
#include "aiformat/leak/git_history.h"
#include "aiformat/leak/report_json.h"
#include "aiformat/testing/temp_directory.h"
#include "leak_test_helpers.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

// 移行元: scripts/leak-checker/git-history.test.mjs。各 TEST の上のコメントが元のテスト名。

namespace {

// NOLINTNEXTLINE(google-build-using-namespace): テスト対象の名前空間 (§C8.1)
using namespace aiformat::leak;
// NOLINTNEXTLINE(google-build-using-namespace): テストの補助 (§C8.1)
using namespace aiformat::leak::testing;
using aiformat::testing::TempDirectory;

const std::vector<Keyword> sample_keywords = {keyword("product-001", "SecretTitle"),
                                              keyword("customer-001", "AcmeCorp")};
const std::string sha1_a(40, 'a');
const std::string sha1_b(40, 'b');
const std::string sha256_c(64, 'c');
const std::string nul_separator(1, '\0');

struct RecordedCall {
    std::string command{};
    std::vector<std::string> arguments{};
    CommandOptions options{};
};

// 呼び出しを記録して、決まった stdout を返す偽の実行関数。
[[nodiscard]] CommandRunner recording_runner(std::vector<RecordedCall>& calls,
                                             std::string standard_output = {}) {
    return [&calls, standard_output = std::move(standard_output)](
               std::string_view command, std::span<const std::string> arguments,
               const CommandOptions& options) -> LeakExpected<std::string> {
        calls.push_back(RecordedCall{.command = std::string(command),
                                     .arguments = {arguments.begin(), arguments.end()},
                                     .options = options});
        return standard_output;
    };
}

[[nodiscard]] std::string commits_to_text(const LeakExpected<std::vector<Commit>>& commits) {
    if (!commits) return "failed: " + commits.error().message;
    aiformat::common::Json array = aiformat::common::Json::array();
    for (const Commit& commit : *commits) {
        aiformat::common::Json json = aiformat::common::Json::object();
        json["commit"] = commit.commit;
        json["message"] = commit.message;
        array.push_back(std::move(json));
    }
    return to_text(array);
}

[[nodiscard]] std::string findings_to_text(
    const LeakExpected<std::vector<CommitFinding>>& findings) {
    if (!findings) return "failed: " + findings.error().message;
    aiformat::common::Json array = aiformat::common::Json::array();
    for (const CommitFinding& finding : *findings) array.push_back(to_json(finding));
    return to_text(array);
}

void run_git(const TempDirectory& root, const std::vector<std::string>& arguments) {
    const auto result = aiformat::common::run_process(
        "git", arguments, aiformat::common::ProcessOptions{.working_directory = root.utf8()});
    ASSERT_TRUE(result.has_value()) << result.error().message;
    ASSERT_EQ(result->exit_code, 0) << result->standard_error;
}

// "parses NUL-separated records into commit and message"
TEST(GitHistory, ParsesNulSeparatedRecordsIntoCommitAndMessage) {
    const std::string standard_output = sha1_a + "\nfeat: add thing\n\nbody line\n" +
                                        nul_separator + sha1_b + "\nchore: tidy\n" + nul_separator;
    EXPECT_EQ(commits_to_text(parse_commit_log(standard_output)),
              R"([{"commit":")" + sha1_a +
                  R"(","message":"feat: add thing\n\nbody line\n"},{"commit":")" + sha1_b +
                  R"(","message":"chore: tidy\n"}])");
}

// "rejects malformed records instead of reporting a false-clean audit"
TEST(GitHistory, RejectsMalformedRecordsInsteadOfReportingAFalseCleanAudit) {
    expect_failure(parse_commit_log(nul_separator + "not-a-sha\nmessage\n" + nul_separator),
                   LeakError::InvalidGitLog, "expected a full commit id");
    // 元のテストの parseCommitLog(Buffer.from("text")) (文字列以外を渡す) は、型で防がれるので C++
    // には無い。
    EXPECT_EQ(commits_to_text(parse_commit_log("")), "[]");
}

// "a commit with no message body still parses"
TEST(GitHistory, ACommitWithNoMessageBodyStillParses) {
    EXPECT_EQ(commits_to_text(parse_commit_log(sha1_a + nul_separator)),
              R"([{"commit":")" + sha1_a + R"(","message":""}])");
}

// "accepts full SHA-256 object ids"
TEST(GitHistory, AcceptsFullSha256ObjectIds) {
    EXPECT_EQ(commits_to_text(parse_commit_log(sha256_c + "\nmessage\n" + nul_separator)),
              R"([{"commit":")" + sha256_c + R"(","message":"message\n"}])");
}

// "reads only refs that reached the remote"
TEST(GitHistory, ReadsOnlyRefsThatReachedTheRemote) {
    std::vector<RecordedCall> calls;
    const auto commits = list_published_commit_messages(
        "C:/repo", PublishedCommitsConfig{.command_runner = recording_runner(calls)});
    ASSERT_TRUE(commits.has_value());
    ASSERT_EQ(calls.size(), 1U);
    EXPECT_EQ(calls[0].command, "git");
    EXPECT_EQ(calls[0].arguments,
              (std::vector<std::string>{"log", "-z", "--remotes=origin", "--format=%H%n%B"}));
    EXPECT_EQ(calls[0].options.working_directory, "C:/repo");
    EXPECT_EQ(calls[0].options.timeout, std::chrono::seconds{120});
}

// "reads a commit message from an actual remote-tracking ref"
TEST(GitHistory, ReadsACommitMessageFromAnActualRemoteTrackingRef) {
    const TempDirectory root("aiformat-history-");
    run_git(root, {"init"});
    run_git(root, {"-c", "commit.gpgsign=false", "-c", "user.name=AIFormat test", "-c",
                   "user.email=aiformat-test@example.invalid", "commit", "--allow-empty", "-m",
                   "published message"});
    run_git(root, {"update-ref", "refs/remotes/origin/main", "HEAD"});

    const auto commits = list_published_commit_messages(root.utf8());
    ASSERT_TRUE(commits.has_value()) << commits.error().message;
    ASSERT_EQ(commits->size(), 1U);
    EXPECT_EQ(aiformat::common::trim((*commits)[0].message), "published message");
    const std::string& commit = (*commits)[0].commit;
    EXPECT_TRUE(commit.size() == 40 || commit.size() == 64);
    EXPECT_EQ(commit.find_first_not_of("0123456789abcdef"), std::string::npos);
}

// "passes a max-count only when a limit is asked for"
TEST(GitHistory, PassesAMaxCountOnlyWhenALimitIsAskedFor) {
    std::vector<RecordedCall> calls;
    ASSERT_TRUE(list_published_commit_messages(
                    "C:/repo", PublishedCommitsConfig{.command_runner = recording_runner(calls)})
                    .has_value());
    ASSERT_TRUE(list_published_commit_messages(
                    "C:/repo",
                    PublishedCommitsConfig{.command_runner = recording_runner(calls), .limit = 5})
                    .has_value());
    ASSERT_EQ(calls.size(), 2U);
    for (const std::string& argument : calls[0].arguments)
        EXPECT_FALSE(argument.starts_with("--max-count"));
    EXPECT_EQ(calls[1].arguments.back(), "--max-count=5");
}

// "reports keyword ids per commit and never the matched value"
// (レポートは共有され得るので、どの語が出たかは id でしか返さない。)
TEST(GitHistory, ReportsKeywordIdsPerCommitAndNeverTheMatchedValue) {
    const std::vector<Commit> commits = {
        {.commit = "aaa1111", .message = "docs: describe SecretTitle rollout"},
        {.commit = "bbb2222", .message = "chore: bump deps"},
        {.commit = "ccc3333", .message = "feat: AcmeCorp portal\n\nalso SecretTitle"},
    };
    const std::string findings = findings_to_text(scan_commit_messages(commits, sample_keywords));
    EXPECT_EQ(findings, R"([{"commit":"aaa1111","keywordIds":["product-001"]},)"
                        R"({"commit":"ccc3333","keywordIds":["customer-001","product-001"]}])");
    EXPECT_FALSE(contains(findings, "SecretTitle"));
    EXPECT_FALSE(contains(findings, "AcmeCorp"));
}

// "matching is case-insensitive so a lowercased mention is not missed"
TEST(GitHistory, MatchingIsCaseInsensitiveSoALowercasedMentionIsNotMissed) {
    const std::vector<Commit> commits = {{.commit = "aaa1111", .message = "fix: secrettitle typo"}};
    EXPECT_EQ(findings_to_text(scan_commit_messages(commits, sample_keywords)),
              R"([{"commit":"aaa1111","keywordIds":["product-001"]}])");
}

// ---- ここから下は移行元に無いテスト。 ----

// git の出力 (外部由来の入力) の崩れた形。
TEST(GitHistoryBoundary, ParsesAndRejectsRecordShapes) {
    // 空白だけのレコードは飛ばす。id の前後の空白は落とす。大文字の 16 進も受け付ける。
    const std::string upper(40, 'A');
    EXPECT_EQ(commits_to_text(parse_commit_log(" \n" + nul_separator + "  " + upper + "  \nmsg" +
                                               nul_separator + "\n\n" + nul_separator)),
              R"([{"commit":")" + upper + R"(","message":"msg"}])");
    // 区切りが無い 1 レコード。
    EXPECT_EQ(commits_to_text(parse_commit_log(sha1_a + "\nonly")),
              R"([{"commit":")" + sha1_a + R"(","message":"only"}])");

    for (const std::string& bad :
         {std::string(39, 'a'), std::string(41, 'a'), std::string(63, 'c'), std::string(65, 'c'),
          std::string(39, 'a') + "g", std::string("HEAD"), sha1_a + " extra",
          sha1_a.substr(0, 20) + " " + sha1_a.substr(20), std::string("\xFF\xFE")}) {
        expect_failure(parse_commit_log(bad + "\nmessage\n" + nul_separator),
                       LeakError::InvalidGitLog, "expected a full commit id");
    }
    // 2 件目だけが壊れていても、全体を失敗にする (読めた分だけ返すと「検出なし」に見える)。
    expect_failure(parse_commit_log(sha1_a + "\nok\n" + nul_separator + "garbage" + nul_separator),
                   LeakError::InvalidGitLog, "expected a full commit id");
}

// 失敗の文言に、読めなかったレコードの中身 (コミットメッセージ) を出さない。
TEST(GitHistoryBoundary, FailureDoesNotQuoteTheRecord) {
    const auto parsed =
        parse_commit_log("SecretTitle is not an id\nSecretTitle body" + nul_separator);
    ASSERT_FALSE(parsed.has_value());
    EXPECT_FALSE(contains(parsed.error().message, "SecretTitle"));
}

TEST(GitHistoryBoundary, PassesTheRemoteNameAndPropagatesRunnerFailures) {
    std::vector<RecordedCall> calls;
    const CommandRunner runner = recording_runner(calls);
    const PublishedCommitsConfig upstream{.command_runner = runner, .remote = "upstream"};
    const auto listed = list_published_commit_messages("/repo", upstream);
    ASSERT_TRUE(listed.has_value());
    EXPECT_EQ(calls[0].arguments[2], "--remotes=upstream");

    const CommandRunner failing = [](std::string_view, std::span<const std::string>,
                                     const CommandOptions&) -> LeakExpected<std::string> {
        return make_failure(LeakError::CommandFailed, "git failed: exit 128");
    };
    expect_failure(
        list_published_commit_messages("/repo", PublishedCommitsConfig{.command_runner = failing}),
        LeakError::CommandFailed, "git failed: exit 128");

    // 実行関数が壊れた出力を返したら、読み取りの失敗になる。
    std::vector<RecordedCall> ignored;
    expect_failure(list_published_commit_messages(
                       "/repo", PublishedCommitsConfig{.command_runner =
                                                           recording_runner(ignored, "not a log")}),
                   LeakError::InvalidGitLog, "expected a full commit id");
}

// 実際の git で、リモートに届いていないコミットを読まないこと・--max-count が効くことを確かめる。
TEST(GitHistoryBoundary, ReadsOnlyPublishedCommitsFromARealRepository) {
    const TempDirectory root("aiformat-history-");
    const std::vector<std::string> identity = {"-c", "commit.gpgsign=false",
                                               "-c", "user.name=AIFormat test",
                                               "-c", "user.email=aiformat-test@example.invalid"};
    const auto commit = [&](const std::string& message) {
        std::vector<std::string> arguments = identity;
        arguments.insert(arguments.end(), {"commit", "--allow-empty", "-m", message});
        run_git(root, arguments);
    };
    run_git(root, {"init"});
    commit("first published\n\nwith a body line");
    commit("second published");
    run_git(root, {"update-ref", "refs/remotes/origin/main", "HEAD"});
    commit("local only, not pushed");

    const auto published = list_published_commit_messages(root.utf8());
    ASSERT_TRUE(published.has_value()) << published.error().message;
    ASSERT_EQ(published->size(), 2U);
    EXPECT_EQ(aiformat::common::trim((*published)[0].message), "second published");
    EXPECT_EQ(aiformat::common::trim((*published)[1].message),
              "first published\n\nwith a body line");

    const auto limited =
        list_published_commit_messages(root.utf8(), PublishedCommitsConfig{.limit = 1});
    ASSERT_TRUE(limited.has_value());
    ASSERT_EQ(limited->size(), 1U);

    // origin 以外のリモートには何も届いていない。
    const auto other =
        list_published_commit_messages(root.utf8(), PublishedCommitsConfig{.remote = "upstream"});
    ASSERT_TRUE(other.has_value());
    EXPECT_TRUE(other->empty());

    // git リポジトリでないディレクトリは、失敗として返る (空の結果にしない)。
    const TempDirectory not_a_repository;
    const auto failed = list_published_commit_messages(not_a_repository.utf8());
    ASSERT_FALSE(failed.has_value());
    EXPECT_EQ(failed.error().code, LeakError::CommandFailed);
    EXPECT_TRUE(failed.error().message.starts_with("git failed: "));
}

// id は重複を除き、Array.prototype.sort の既定の順 (UTF-16 の単位) に並べる。
TEST(GitHistoryBoundary, SortsAndDeduplicatesKeywordIds) {
    const std::vector<Keyword> keywords = {keyword("b-id", "beta"), keyword("B-id", "gamma"),
                                           keyword("a-id", "alpha"), keyword("10", "ten"),
                                           keyword("9", "nine")};
    const std::vector<Commit> commits = {
        {.commit = "c1", .message = "beta alpha\ngamma beta\nten nine alpha"},
    };
    EXPECT_EQ(findings_to_text(scan_commit_messages(commits, keywords)),
              R"([{"commit":"c1","keywordIds":["10","9","B-id","a-id","b-id"]}])");
    expect_failure(scan_commit_messages(commits, std::vector<Keyword>{keyword("", "x")}),
                   LeakError::InvalidKeywordConfig, "keyword id");
    EXPECT_EQ(findings_to_text(scan_commit_messages({}, keywords)), "[]");
}

} // namespace
