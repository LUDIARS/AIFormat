#include "aiformat/common/json.h"
#include "aiformat/leak_app_testing/fixtures.h"
#include "aiformat/leak_cli/console.h"
#include "aiformat/public_history_audit/cli.h"
#include "aiformat/public_history_audit/options.h"
#include "aiformat/testing/temp_directory.h"

#include <gtest/gtest.h>

#include <array>
#include <string>
#include <string_view>
#include <vector>

// aiformat-public-history-audit の全体 (aiformat::public_history_audit::run) を、プロセスを
// 起動せずに確かめる。 git は本物を一時ディレクトリのリポジトリに対して実行し、gh
// は偽の実行関数に差し替える (GitHub へは接続しない)。
//
// 移行元 (scripts/github-public-history-audit.mjs) にはテストが無い。期待値は、同じ入力を作って
// 移行元を実行して得た出力と同じ形 (コミット id だけは、テストが作ったリポジトリから読む)。

namespace {

using aiformat::leak_app_testing::commit;
using aiformat::leak_app_testing::contains;
using aiformat::leak_app_testing::FakeGh;
using aiformat::leak_app_testing::git_output;
using aiformat::leak_app_testing::inventory_json;
using aiformat::leak_app_testing::make_repository;
using aiformat::leak_app_testing::path_in;
using aiformat::leak_app_testing::publish;
using aiformat::leak_app_testing::read_text;
using aiformat::leak_app_testing::repository_json;
using aiformat::leak_cli::ConsoleCapture;
using aiformat::public_history_audit::Dependencies;
using aiformat::testing::TempDirectory;

struct RunResult {
    int exit_code = -1;
    std::string standard_output{};
    std::string standard_error{};
};

// 公開の PublicDocs (届いたコミット 3 つのうち 2 つが登録語を含む。届いていないコミットが 1 つ)、
// 公開でない PrivateDocs、 所見の無い公開の CleanPublic がある ワークスペース。一覧には checkout
// の無い公開の MissingPublic もある。
class HistoryFixture {
public:
    HistoryFixture() {
        make_repository(root_, "ws/PublicDocs", "https://github.com/Example/PublicDocs.git");
        commit(root_, "ws/PublicDocs", "docs: describe HiddenProject rollout on buildbox7");
        oldest_commit_ = git_output(root_, "ws/PublicDocs", {"rev-parse", "HEAD"});
        commit(root_, "ws/PublicDocs", "docs: tidy");
        // 語は大文字と小文字を区別せずに当たる。
        commit(root_, "ws/PublicDocs", "docs: mention hiddenproject again");
        newest_commit_ = git_output(root_, "ws/PublicDocs", {"rev-parse", "HEAD"});
        publish(root_, "ws/PublicDocs");
        // リモートに届いていないコミットは調べない。
        commit(root_, "ws/PublicDocs", "wip: HiddenProject not pushed");
        unpublished_commit_ = git_output(root_, "ws/PublicDocs", {"rev-parse", "HEAD"});

        make_repository(root_, "ws/PrivateDocs", "git@github.com:Example/PrivateDocs.git");
        commit(root_, "ws/PrivateDocs", "private: HiddenProject");
        private_commit_ = git_output(root_, "ws/PrivateDocs", {"rev-parse", "HEAD"});
        publish(root_, "ws/PrivateDocs");

        make_repository(root_, "ws/CleanPublic", "https://github.com/Example/CleanPublic.git");
        commit(root_, "ws/CleanPublic", "clean");
        publish(root_, "ws/CleanPublic");

        root_.write_file("keywords.json",
                         R"({"keywords":[{"id":"engagement-1","value":"HiddenProject"},)"
                         R"({"id":"machine-1","value":"buildbox7","category":"machine-name"}]})");
        root_.write_file("keywords-nomatch.json",
                         R"({"keywords":[{"id":"unused-1","value":"nothing-matches-this-zz"}]})");
        const std::array repositories = {
            repository_json("Example/PublicDocs", "PUBLIC", "Public docs"),
            repository_json("Example/PrivateDocs", "PRIVATE", "Private docs"),
            repository_json("Example/CleanPublic", "PUBLIC", ""),
            repository_json("Example/MissingPublic", "PUBLIC", ""),
        };
        gh_.set_inventory("Example", inventory_json(repositories));
    }

    [[nodiscard]] const TempDirectory& root() const noexcept { return root_; }
    [[nodiscard]] FakeGh& gh() noexcept { return gh_; }
    [[nodiscard]] const FakeGh& gh() const noexcept { return gh_; }
    [[nodiscard]] const std::string& oldest_commit() const noexcept { return oldest_commit_; }
    [[nodiscard]] const std::string& newest_commit() const noexcept { return newest_commit_; }
    [[nodiscard]] const std::string& unpublished_commit() const noexcept {
        return unpublished_commit_;
    }
    [[nodiscard]] const std::string& private_commit() const noexcept { return private_commit_; }

    // --org Example --workspace <ws> --keywords-file <keywords> に extra を続けた引数。
    [[nodiscard]] std::vector<std::string> arguments(
        const std::vector<std::string>& extra = {},
        std::string_view keywords = "keywords.json") const {
        std::vector<std::string> result = {"--org",           "Example",
                                           "--workspace",     path_in(root_, "ws"),
                                           "--keywords-file", path_in(root_, keywords)};
        result.insert(result.end(), extra.begin(), extra.end());
        return result;
    }

    [[nodiscard]] RunResult run(const std::vector<std::string>& arguments) const {
        const ConsoleCapture capture;
        const int exit_code = aiformat::public_history_audit::run(
            arguments, Dependencies{.command_runner = gh_.runner()}, capture.console());
        return RunResult{.exit_code = exit_code,
                         .standard_output = capture.standard_output(),
                         .standard_error = capture.standard_error()};
    }

    // 2 件の所見がある、Node 版と同じ形のレポート (JSON.stringify(report, null, 2) と改行)。
    [[nodiscard]] std::string expected_report() const {
        return "{\n"
               "  \"script\": \"github-public-history-audit\",\n"
               "  \"gate\": false,\n"
               "  \"scope\": \"commit messages reachable from remote refs of local public "
               "repositories\",\n"
               "  \"findings\": [\n"
               "    {\n"
               "      \"repository\": \"Example/PublicDocs\",\n"
               "      \"surface\": \"published-commit-message\",\n"
               "      \"commit\": \"" +
               newest_commit_ +
               "\",\n"
               "      \"keywordIds\": [\n"
               "        \"engagement-1\"\n"
               "      ]\n"
               "    },\n"
               "    {\n"
               "      \"repository\": \"Example/PublicDocs\",\n"
               "      \"surface\": \"published-commit-message\",\n"
               "      \"commit\": \"" +
               oldest_commit_ +
               "\",\n"
               "      \"keywordIds\": [\n"
               "        \"engagement-1\",\n"
               "        \"machine-1\"\n"
               "      ]\n"
               "    }\n"
               "  ],\n"
               "  \"errors\": [],\n"
               "  \"metrics\": {\n"
               "    \"publicRepositoriesScanned\": 2,\n"
               "    \"checkoutsScanned\": 2,\n"
               "    \"findingCount\": 2\n"
               "  }\n"
               "}\n";
    }

private:
    TempDirectory root_;
    FakeGh gh_;
    std::string oldest_commit_;
    std::string newest_commit_;
    std::string unpublished_commit_;
    std::string private_commit_;
};

// 出してはいけない値: 登録語の値、コミットの文言、公開でないリポジトリの名前とコミット、
// 届いていないコミット、ワークスペースの場所。
void expect_no_secrets(const HistoryFixture& fixture, std::string_view text) {
    for (const std::string& secret :
         {std::string("HiddenProject"), std::string("hiddenproject"), std::string("buildbox7"),
          std::string("rollout"), std::string("tidy"), std::string("PrivateDocs"),
          fixture.private_commit(), fixture.unpublished_commit(), fixture.root().utf8()}) {
        EXPECT_FALSE(contains(text, secret)) << "a private value reached the output";
    }
}

TEST(PublicHistoryAuditCli, PrintsTheJsonReportByDefault) {
    const HistoryFixture fixture;
    ASSERT_EQ(fixture.oldest_commit().size(), 40U);
    const RunResult result = fixture.run(fixture.arguments());

    EXPECT_EQ(result.exit_code, aiformat::public_history_audit::kExitFindings);
    EXPECT_EQ(result.standard_output, fixture.expected_report());
    EXPECT_EQ(result.standard_error, "");
    expect_no_secrets(fixture, result.standard_output);

    // --json を付けても同じ。
    const RunResult json = fixture.run(fixture.arguments({"--json"}));
    EXPECT_EQ(json.exit_code, 1);
    EXPECT_EQ(json.standard_output, result.standard_output);
}

TEST(PublicHistoryAuditCli, OutputWritesTheReportAndPrintsASummary) {
    const HistoryFixture fixture;
    const std::string output = path_in(fixture.root(), "report.json");
    const RunResult result = fixture.run(fixture.arguments({"--output", output}));

    EXPECT_EQ(result.exit_code, 1);
    EXPECT_EQ(result.standard_output,
              "history audit: 2 finding(s) across 2 public repositories (2 checkouts).\n");
    EXPECT_EQ(result.standard_error, "");
    EXPECT_EQ(read_text(output), fixture.expected_report());

    // --json も付けると、ファイルと標準出力の両方にレポートを出す。
    const RunResult both = fixture.run(fixture.arguments({"--output", output, "--json"}));
    EXPECT_EQ(both.exit_code, 1);
    EXPECT_EQ(both.standard_output, fixture.expected_report());
    EXPECT_EQ(read_text(output), fixture.expected_report());
}

// 進み具合の表示でも、リポジトリは名前ではなくハッシュのラベルで指す。
TEST(PublicHistoryAuditCli, VerboseNamesRepositoriesOnlyByRedactedLabels) {
    const HistoryFixture fixture;
    const RunResult result = fixture.run(fixture.arguments({"--verbose"}));

    EXPECT_EQ(result.exit_code, 1);
    EXPECT_EQ(result.standard_output, fixture.expected_report());
    EXPECT_EQ(result.standard_error,
              "[history] private-repository:99a9c5b3a5d4\n"
              "[history] private-repository:7bd7f64341c3\n");
    expect_no_secrets(fixture, result.standard_error);
    EXPECT_FALSE(contains(result.standard_error, "PublicDocs"));
}

// --limit は、checkout ごとに新しい方から読むコミットの数。
TEST(PublicHistoryAuditCli, LimitReadsOnlyTheNewestCommits) {
    const HistoryFixture fixture;
    const RunResult result = fixture.run(fixture.arguments({"--limit", "1"}));

    EXPECT_EQ(result.exit_code, 1);
    const auto report = aiformat::common::parse_json(result.standard_output);
    ASSERT_TRUE(report.has_value());
    ASSERT_EQ((*report)["findings"].size(), 1U);
    EXPECT_EQ((*report)["findings"][0]["commit"], fixture.newest_commit());
    EXPECT_EQ((*report)["findings"][0]["keywordIds"].dump(), R"(["engagement-1"])");
    EXPECT_EQ((*report)["metrics"].dump(),
              R"({"publicRepositoriesScanned":2,"checkoutsScanned":2,"findingCount":1})");

    // 0 は全件。
    const RunResult all = fixture.run(fixture.arguments({"--limit", "0"}));
    EXPECT_EQ(all.standard_output, fixture.expected_report());
}

TEST(PublicHistoryAuditCli, CleanHistoryOpensTheGateAndExitsZero) {
    const HistoryFixture fixture;
    const RunResult result = fixture.run(fixture.arguments({}, "keywords-nomatch.json"));

    EXPECT_EQ(result.exit_code, aiformat::public_history_audit::kExitClean);
    EXPECT_EQ(result.standard_output,
              "{\n"
              "  \"script\": \"github-public-history-audit\",\n"
              "  \"gate\": true,\n"
              "  \"scope\": \"commit messages reachable from remote refs of local public "
              "repositories\",\n"
              "  \"findings\": [],\n"
              "  \"errors\": [],\n"
              "  \"metrics\": {\n"
              "    \"publicRepositoriesScanned\": 2,\n"
              "    \"checkoutsScanned\": 2,\n"
              "    \"findingCount\": 0\n"
              "  }\n"
              "}\n");
    EXPECT_EQ(result.standard_error, "");
}

TEST(PublicHistoryAuditCli, AsksGhOncePerOrganization) {
    HistoryFixture fixture;
    const std::array repositories = {repository_json("OtherOrg/Thing", "PUBLIC", "")};
    fixture.gh().set_inventory("OtherOrg", inventory_json(repositories));

    const RunResult result = fixture.run(fixture.arguments({"--org", "OtherOrg"}));

    EXPECT_EQ(result.exit_code, 1);
    ASSERT_EQ(fixture.gh().calls().size(), 2U);
    EXPECT_EQ(fixture.gh().calls()[0],
              (std::vector<std::string>{
                  "repo", "list", "Example", "--limit", "1000", "--json",
                  "name,nameWithOwner,visibility,url,isArchived,isEmpty,description"}));
    EXPECT_EQ(fixture.gh().calls()[1][2], "OtherOrg");
}

// 失敗は "Error: <文言>"、空行、使い方の順に標準エラーへ出し、2 で終わる (Node 版と同じ形)。
TEST(PublicHistoryAuditCli, FailuresPrintTheMessageAndUsage) {
    const HistoryFixture fixture;
    const std::string usage = std::string(aiformat::public_history_audit::kUsage) + "\n";

    const RunResult none = fixture.run({});
    EXPECT_EQ(none.exit_code, aiformat::public_history_audit::kExitFailure);
    EXPECT_EQ(none.standard_output, "");
    EXPECT_EQ(none.standard_error, "Error: At least one --org is required.\n\n" + usage);

    const RunResult unknown = fixture.run(fixture.arguments({"--bogus"}));
    EXPECT_EQ(unknown.exit_code, 2);
    EXPECT_EQ(unknown.standard_error, "Error: Unknown argument: --bogus\n\n" + usage);

    const RunResult bad_limit = fixture.run(fixture.arguments({"--limit", "-1"}));
    EXPECT_EQ(bad_limit.exit_code, 2);
    EXPECT_EQ(bad_limit.standard_error,
              "Error: --limit must be a non-negative integer.\n\n" + usage);
    EXPECT_TRUE(fixture.gh().calls().empty()) << "引数の誤りでは gh を呼ばない";

    const RunResult no_organization =
        fixture.run({"--org", "NoSuchOrg", "--workspace", path_in(fixture.root(), "ws"),
                     "--keywords-file", path_in(fixture.root(), "keywords.json")});
    EXPECT_EQ(no_organization.exit_code, 2);
    EXPECT_EQ(no_organization.standard_output, "");
    EXPECT_EQ(no_organization.standard_error,
              "Error: gh failed: GraphQL: Could not resolve to a Repository.\n\n" + usage);
}

TEST(PublicHistoryAuditCli, HelpPrintsUsageAndExitsZero) {
    const HistoryFixture fixture;
    for (const char* flag : {"--help", "-h"}) {
        const RunResult result = fixture.run({flag});
        EXPECT_EQ(result.exit_code, 0);
        EXPECT_EQ(result.standard_output,
                  std::string(aiformat::public_history_audit::kUsage) + "\n");
        EXPECT_EQ(result.standard_error, "");
    }
    // --help があれば、ほかの必須の引数は確かめない。
    EXPECT_EQ(fixture.run({"--help", "--org", "Example"}).exit_code, 0);
}

// 語のファイルが壊れているときの文言に、登録語の値もファイルの場所も出さない。
TEST(PublicHistoryAuditCli, BrokenKeywordFileFailsWithoutLeakingValuesOrPaths) {
    const HistoryFixture fixture;
    fixture.root().write_file("keywords-dup.json",
                              R"({"keywords":[{"id":"dup","value":"FirstSecretValue"},)"
                              R"({"id":"dup","value":"SecondSecretValue"}]})");
    fixture.root().write_file("keywords-broken.json", R"({"keywords":["UnfinishedSecret")");

    for (const char* file : {"keywords-dup.json", "keywords-broken.json"}) {
        const RunResult result = fixture.run(fixture.arguments({}, file));
        EXPECT_EQ(result.exit_code, 2) << file;
        EXPECT_EQ(result.standard_output, "") << file;
        EXPECT_TRUE(result.standard_error.starts_with("Error: ")) << file;
        for (const char* secret : {"FirstSecretValue", "SecondSecretValue", "UnfinishedSecret"})
            EXPECT_FALSE(contains(result.standard_error, secret)) << file;
        EXPECT_FALSE(contains(result.standard_error, fixture.root().utf8())) << file;
        EXPECT_TRUE(fixture.gh().calls().empty()) << "語を読めなければ gh を呼ばない";
    }
}

TEST(PublicHistoryAuditCli, ReportFileThatCannotBeWrittenFailsWithoutAPath) {
    const HistoryFixture fixture;
    const RunResult result = fixture.run(
        fixture.arguments({"--output", path_in(fixture.root(), "missing-directory/report.json")}));

    EXPECT_EQ(result.exit_code, 2);
    EXPECT_EQ(result.standard_output, "");
    EXPECT_TRUE(result.standard_error.starts_with("Error: Cannot write the report file.\n\n"));
    EXPECT_FALSE(contains(result.standard_error, "missing-directory"));
}

} // namespace
