#include "aiformat/common/json.h"
#include "aiformat/leak_app_testing/fixtures.h"
#include "aiformat/leak_cli/console.h"
#include "aiformat/public_leak_audit/audit.h"
#include "aiformat/public_leak_audit/cli.h"
#include "aiformat/public_leak_audit/options.h"
#include "aiformat/testing/temp_directory.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

// aiformat-public-leak-audit の全体 (aiformat::public_leak_audit::run) を、プロセスを起動せずに
// 確かめる。 git は本物を一時ディレクトリのリポジトリに対して実行し、gh は偽の実行関数に差し替える
// (GitHub へは接続しない)。
//
// 期待値は、同じ入力を作って移行元 (scripts/github-public-leak-audit.mjs) を実行して得た出力。
// 違うのは、失敗の文言の先頭のプログラム名だけ。

namespace {

using aiformat::leak_app_testing::contains;
using aiformat::leak_app_testing::count_of;
using aiformat::leak_app_testing::FakeGh;
using aiformat::leak_app_testing::inventory_json;
using aiformat::leak_app_testing::make_repository;
using aiformat::leak_app_testing::path_in;
using aiformat::leak_app_testing::read_text;
using aiformat::leak_app_testing::repository_json;
using aiformat::leak_app_testing::track_all;
using aiformat::leak_cli::ConsoleCapture;
using aiformat::public_leak_audit::AuditDependencies;
using aiformat::public_leak_audit::AuditFailure;
using aiformat::public_leak_audit::AuditFinding;
using aiformat::public_leak_audit::AuditReport;
using aiformat::public_leak_audit::Surface;
using aiformat::testing::TempDirectory;

struct RunResult {
    int exit_code = -1;
    std::string standard_output{};
    std::string standard_error{};
};

// private IP の形をした値。検出器に当たる形をソースに直書きしない。
[[nodiscard]] std::string private_address() { return std::string("10.20").append(".30.40"); }

// 公開の PublicDocs と、公開でない PrivateDocs の checkout があるワークスペース。一覧には、
// ローカルに checkout が 無い公開の PublicTools もある (説明に登録語を含む)。
class AuditFixture {
public:
    AuditFixture() {
        make_repository(root_, "ws/PublicDocs", "https://github.com/Example/PublicDocs.git");
        root_.make_directory("ws/PublicDocs/docs");
        root_.write_file("ws/PublicDocs/README.md",
                         "Intro\nThis line mentions HiddenProject.\nSee PrivateDocs for more.\n");
        root_.write_file("ws/PublicDocs/docs/net.md",
                         "host " + private_address() + " is the build box\nbuildbox7 runs it\n");
        track_all(root_, "ws/PublicDocs");
        // 追跡していないファイルは調べない。
        root_.write_file("ws/PublicDocs/untracked.md", "HiddenProject untracked\n");

        make_repository(root_, "ws/PrivateDocs", "git@github.com:Example/PrivateDocs.git");
        root_.write_file("ws/PrivateDocs/notes.md", "HiddenProject is described here\n");
        track_all(root_, "ws/PrivateDocs");

        root_.write_file("keywords.json",
                         R"({"keywords":[{"id":"engagement-1","value":"HiddenProject"},)"
                         R"({"id":"machine-1","value":"buildbox7","category":"machine-name"}],)"
                         R"("categories":{"private-ip":"enforce"}})");
        const std::array repositories = {
            repository_json("Example/PublicDocs", "PUBLIC", "Public docs"),
            repository_json("Example/PrivateDocs", "PRIVATE", "Private docs"),
            repository_json("Example/PublicTools", "PUBLIC", "Tools for HiddenProject"),
        };
        gh_.set_inventory("Example", inventory_json(repositories));
    }

    [[nodiscard]] const TempDirectory& root() const noexcept { return root_; }
    [[nodiscard]] FakeGh& gh() noexcept { return gh_; }
    [[nodiscard]] const FakeGh& gh() const noexcept { return gh_; }

    // --org Example --workspace <ws> --keywords-file <keywords.json> に extra を続けた引数。
    [[nodiscard]] std::vector<std::string> arguments(
        const std::vector<std::string>& extra = {},
        std::string_view keywords = "keywords.json") const {
        std::vector<std::string> result = {"--org", "Example", "--workspace", path_in(root_, "ws")};
        if (!keywords.empty()) {
            result.emplace_back("--keywords-file");
            result.push_back(path_in(root_, keywords));
        }
        result.insert(result.end(), extra.begin(), extra.end());
        return result;
    }

    [[nodiscard]] RunResult run(const std::vector<std::string>& arguments) const {
        const ConsoleCapture capture;
        const int exit_code = aiformat::public_leak_audit::run(
            arguments, AuditDependencies{.command_runner = gh_.runner()}, capture.console());
        return RunResult{.exit_code = exit_code,
                         .standard_output = capture.standard_output(),
                         .standard_error = capture.standard_error()};
    }

    // 一覧に無く、gh に尋ねても分からない名前の checkout を足す。
    void add_unknown_checkout() const {
        make_repository(root_, "ws/Ghost", "https://github.com/Example/Ghost.git");
        root_.write_file("ws/Ghost/a.md", "HiddenProject\n");
        track_all(root_, "ws/Ghost");
    }

    // 所見が 1 件も出ない入力にする (README から名前を消し、どこにも当たらない語だけにする)。
    void make_clean() {
        root_.write_file("ws/PublicDocs/README.md", "Intro\n");
        root_.write_file("keywords-nomatch.json",
                         R"({"keywords":[{"id":"unused-1","value":"nothing-matches-this-zz"}],)"
                         R"("categories":{"private-ip":"off","local-path":"off"}})");
        const std::array repositories = {
            repository_json("Example/PublicDocs", "PUBLIC", "Public docs"),
            repository_json("Example/PrivateDocs", "PRIVATE", "Private docs"),
        };
        gh_.set_inventory("Example", inventory_json(repositories));
    }

private:
    TempDirectory root_;
    FakeGh gh_;
};

// 出してはいけない値: 登録語の値、公開でないリポジトリの名前、ワークスペースの場所、
// 行の本文、追跡していないファイル。
void expect_no_secrets(const AuditFixture& fixture, std::string_view text) {
    for (const std::string& secret :
         {std::string("HiddenProject"), std::string("buildbox7"), std::string("PrivateDocs"),
          private_address(), fixture.root().utf8(), std::string("build box"),
          std::string("untracked"), std::string("notes.md")}) {
        EXPECT_FALSE(contains(text, secret)) << "a private value reached the output";
    }
}

constexpr std::string_view kHumanSummary =
    "Scope: public metadata and Git-tracked files in existing local workspace repositories\n"
    "Organizations: Example\n"
    "Target organizations: Example\n"
    "Local public repositories scanned: 1\n"
    "Local private repositories scanned: 1\n"
    "Private findings ignored: 1\n"
    "Public repositories missing locally: 1\n"
    "Keyword labels checked: 4\n"
    "Findings by category: keyword=3, machine-name=1, private-ip=1\n"
    "Advisory findings (not gating): 1\n"
    "  Example/PublicDocs: keyword=2, private-ip=1, machine-name=1\n"
    "  Example/PublicTools: keyword=1\n";

constexpr std::string_view kHumanFindings =
    "FOUND: 4 public private-reference finding(s).\n"
    "  Example/PublicTools metadata:description [engagement-1]\n"
    "  Example/PublicDocs/README.md:2 [engagement-1]\n"
    "  Example/PublicDocs/README.md:3 [private-repo:4c5226eeeb84]\n"
    "  Example/PublicDocs/docs/net.md:1 [private-ip]\n";

// Node 版の JSON.stringify(report) と同じキーの並び (空白を除いた形)。
constexpr std::string_view kReportJson =
    R"({"script":"github-public-leak-audit","gate":false,)"
    R"("scope":"public metadata and Git-tracked files in existing local workspace repositories",)"
    R"("organizations":["Example"],"targetOrganizations":["Example"],)"
    R"("findings":[{"repository":"Example/PublicTools","surface":"metadata",)"
    R"("field":"description","keywordIds":["engagement-1"]},)"
    R"({"repository":"Example/PublicDocs","surface":"local-tracked-files","path":"README.md",)"
    R"("line":2,"keywordIds":["engagement-1"]},)"
    R"({"repository":"Example/PublicDocs","surface":"local-tracked-files","path":"README.md",)"
    R"("line":3,"keywordIds":["private-repo:4c5226eeeb84"]},)"
    R"({"repository":"Example/PublicDocs","surface":"local-tracked-files","path":"docs/net.md",)"
    R"("line":1,"keywordIds":["private-ip"],"kinds":["private-ip"]}],)"
    R"("advisoryFindings":[{"repository":"Example/PublicDocs","surface":"local-tracked-files",)"
    R"("path":"docs/net.md","line":2,"keywordIds":["machine-1"],"kinds":["machine-name"]}],)"
    R"("errors":[],"skipped":{"publicRepositoriesMissingLocally":["Example/PublicTools"]},)"
    R"("metrics":{"localPublicRepositoriesScanned":1,"localPrivateRepositoriesScanned":1,)"
    R"("privateFindingsIgnored":1,"publicRepositoriesMissingLocally":1,)"
    R"("unclassifiedLocalRepositories":0,"keywordLabelsChecked":4,)"
    R"("detectorsChecked":["private-ip","local-path"],"advisoryFindings":1,)"
    R"("findingsByCategory":{"keyword":3,"machine-name":1,"private-ip":1},)"
    R"("findingsByRepository":{"Example/PublicDocs":{"keyword":2,"private-ip":1,"machine-name":1},)"
    R"("Example/PublicTools":{"keyword":1}}}})";

// text を JSON として読み、空白を除いた形に直す (キーの並びは保つ)。読めなければ空の文字列。
[[nodiscard]] std::string compact_json(std::string_view text) {
    const auto parsed = aiformat::common::parse_json(text);
    EXPECT_TRUE(parsed.has_value()) << "the output is not JSON";
    return parsed ? parsed->dump() : std::string();
}

TEST(PublicLeakAuditRun, JsonReportHasTheSameKeysOrderAndValuesAsNode) {
    const AuditFixture fixture;
    const RunResult result = fixture.run(fixture.arguments({"--json"}));

    EXPECT_EQ(result.exit_code, aiformat::public_leak_audit::kExitFindings);
    EXPECT_EQ(compact_json(result.standard_output), kReportJson);
    // JSON.stringify(report, null, 2) と同じ字下げで、末尾は改行 1 つ。
    EXPECT_TRUE(result.standard_output.starts_with(
        "{\n  \"script\": \"github-public-leak-audit\",\n  \"gate\": false,\n"));
    EXPECT_TRUE(contains(result.standard_output, "\n  \"errors\": [],\n"));
    EXPECT_TRUE(result.standard_output.ends_with("\n    }\n  }\n}\n"));
    EXPECT_EQ(result.standard_error, "");
    expect_no_secrets(fixture, result.standard_output);
}

TEST(PublicLeakAuditRun, HumanReportPutsCountsOnStdoutAndFindingsOnStderr) {
    const AuditFixture fixture;
    const RunResult result = fixture.run(fixture.arguments());

    EXPECT_EQ(result.exit_code, 1);
    EXPECT_EQ(result.standard_output, kHumanSummary);
    EXPECT_EQ(result.standard_error, kHumanFindings);
    expect_no_secrets(fixture, result.standard_output + result.standard_error);
}

TEST(PublicLeakAuditRun, VerboseReportsProgressWithoutNamingPrivateRepositories) {
    const AuditFixture fixture;
    const RunResult result = fixture.run(fixture.arguments({"--verbose"}));

    EXPECT_EQ(result.exit_code, 1);
    EXPECT_EQ(result.standard_output, kHumanSummary);
    EXPECT_EQ(result.standard_error,
              "[inventory] Example\n"
              "[scan] private-repository:70c07a129356 (private)\n"
              "[scan] Example/PublicDocs (public)\n" +
                  std::string(kHumanFindings));
    expect_no_secrets(fixture, result.standard_output + result.standard_error);
}

TEST(PublicLeakAuditRun, AsksGhOnlyForTheInventory) {
    const AuditFixture fixture;
    const RunResult result = fixture.run(fixture.arguments({"--json"}));

    EXPECT_EQ(result.exit_code, 1);
    ASSERT_EQ(fixture.gh().calls().size(), 1U);
    EXPECT_EQ(fixture.gh().calls().front(),
              (std::vector<std::string>{
                  "repo", "list", "Example", "--limit", "1000", "--json",
                  "name,nameWithOwner,visibility,url,isArchived,isEmpty,description"}));
}

TEST(PublicLeakAuditRun, WritesTheReportFileAndKeepsTheHumanOutput) {
    const AuditFixture fixture;
    const std::string output = path_in(fixture.root(), "report.json");
    const RunResult result = fixture.run(fixture.arguments({"--output", output}));

    EXPECT_EQ(result.exit_code, 1);
    EXPECT_EQ(result.standard_output, kHumanSummary);
    EXPECT_EQ(result.standard_error, kHumanFindings);
    const std::string written = read_text(output);
    EXPECT_EQ(compact_json(written), kReportJson);
    EXPECT_TRUE(written.ends_with("}\n"));
    EXPECT_FALSE(written.ends_with("}\n\n"));
    expect_no_secrets(fixture, written);
}

TEST(PublicLeakAuditRun, JsonAndOutputTogetherCarryTheSameReport) {
    const AuditFixture fixture;
    const std::string output = path_in(fixture.root(), "report.json");
    const RunResult result = fixture.run(fixture.arguments({"--output", output, "--json"}));

    EXPECT_EQ(result.exit_code, 1);
    EXPECT_EQ(result.standard_output, read_text(output));
    EXPECT_EQ(result.standard_error, "");
}

TEST(PublicLeakAuditRun, CleanAuditOpensTheGateAndExitsZero) {
    AuditFixture fixture;
    fixture.make_clean();

    const RunResult human = fixture.run(fixture.arguments({}, "keywords-nomatch.json"));
    EXPECT_EQ(human.exit_code, aiformat::public_leak_audit::kExitClean);
    EXPECT_EQ(human.standard_output,
              "Scope: public metadata and Git-tracked files in existing local workspace "
              "repositories\n"
              "Organizations: Example\n"
              "Target organizations: Example\n"
              "Local public repositories scanned: 1\n"
              "Local private repositories scanned: 1\n"
              "Private findings ignored: 0\n"
              "Public repositories missing locally: 0\n"
              "Keyword labels checked: 3\n"
              "CLEAN: no public private-reference findings.\n");
    EXPECT_EQ(human.standard_error, "");

    const RunResult json = fixture.run(fixture.arguments({"--json"}, "keywords-nomatch.json"));
    EXPECT_EQ(json.exit_code, 0);
    EXPECT_EQ(
        compact_json(json.standard_output),
        R"({"script":"github-public-leak-audit","gate":true,)"
        R"("scope":"public metadata and Git-tracked files in existing local workspace repositories",)"
        R"("organizations":["Example"],"targetOrganizations":["Example"],"findings":[],)"
        R"("advisoryFindings":[],"errors":[],"skipped":{"publicRepositoriesMissingLocally":[]},)"
        R"("metrics":{"localPublicRepositoriesScanned":1,"localPrivateRepositoriesScanned":1,)"
        R"("privateFindingsIgnored":0,"publicRepositoriesMissingLocally":0,)"
        R"("unclassifiedLocalRepositories":0,"keywordLabelsChecked":3,"detectorsChecked":[],)"
        R"("advisoryFindings":0,"findingsByCategory":{},"findingsByRepository":{}}})");
}

// 語のファイルが無くても、公開でないリポジトリの名前から作った語で調べる。種類の扱いは既定
// (private-ip は advisory)。
TEST(PublicLeakAuditRun, WithoutAKeywordFileUsesPrivateRepositoryNamesAndDefaultCategories) {
    const AuditFixture fixture;
    const RunResult result = fixture.run(fixture.arguments({"--json"}, ""));

    EXPECT_EQ(result.exit_code, 1);
    const auto report = aiformat::common::parse_json(result.standard_output);
    ASSERT_TRUE(report.has_value());
    EXPECT_EQ((*report)["findings"].dump(),
              R"([{"repository":"Example/PublicDocs","surface":"local-tracked-files",)"
              R"("path":"README.md","line":3,"keywordIds":["private-repo:4c5226eeeb84"]}])");
    EXPECT_EQ((*report)["advisoryFindings"].dump(),
              R"([{"repository":"Example/PublicDocs","surface":"local-tracked-files",)"
              R"("path":"docs/net.md","line":1,"keywordIds":["private-ip"],)"
              R"("kinds":["private-ip"]}])");
    EXPECT_EQ((*report)["metrics"]["keywordLabelsChecked"], 2);
    EXPECT_EQ((*report)["metrics"]["privateFindingsIgnored"], 0);
    expect_no_secrets(fixture, result.standard_output + result.standard_error);
}

// 公開かどうか確かめられない checkout があると、監査は終わっていない (終了コード 2)。
// その名前は出さない。
TEST(PublicLeakAuditRun, UnclassifiedCheckoutMakesTheAuditIncompleteWithoutNamingIt) {
    const AuditFixture fixture;
    fixture.add_unknown_checkout();

    const RunResult human = fixture.run(fixture.arguments());
    EXPECT_EQ(human.exit_code, aiformat::public_leak_audit::kExitFailure);
    EXPECT_EQ(human.standard_output, kHumanSummary);
    EXPECT_EQ(human.standard_error,
              std::string(kHumanFindings) +
                  "INCOMPLETE: visibility: Repository details suppressed because visibility is "
                  "not confirmed public.\n");
    EXPECT_FALSE(contains(human.standard_output + human.standard_error, "Ghost"));

    const RunResult json = fixture.run(fixture.arguments({"--json"}));
    EXPECT_EQ(json.exit_code, 2);
    const auto report = aiformat::common::parse_json(json.standard_output);
    ASSERT_TRUE(report.has_value());
    EXPECT_EQ((*report)["errors"].dump(),
              R"([{"stage":"visibility","repository":"private-repository:67616ee5a630",)"
              R"("message":"Repository details suppressed because visibility is not confirmed )"
              R"(public."}])");
    EXPECT_EQ((*report)["gate"], false);
    EXPECT_EQ((*report)["metrics"]["unclassifiedLocalRepositories"], 1);
    EXPECT_FALSE(contains(json.standard_output, "Ghost"));
    expect_no_secrets(fixture, json.standard_output + json.standard_error);
    // gh には、一覧と、分からなかった名前の 1 回ずつを尋ねる (2 回実行したので計 4 回)。
    ASSERT_EQ(fixture.gh().calls().size(), 4U);
    EXPECT_EQ(fixture.gh().calls()[1],
              (std::vector<std::string>{
                  "repo", "view", "Example/Ghost", "--json",
                  "name,nameWithOwner,visibility,url,isArchived,isEmpty,description"}));
}

// 改名されたリポジトリの checkout (origin が古い名前) は、gh に今の名前を尋ねて、その名前で調べる。
TEST(PublicLeakAuditRun, RenamedCheckoutIsScannedUnderItsCurrentName) {
    AuditFixture fixture;
    make_repository(fixture.root(), "ws/Renamed", "https://github.com/Example/OldName");
    fixture.root().write_file("ws/Renamed/tool.md", "buildbox7 here\nHiddenProject\n");
    track_all(fixture.root(), "ws/Renamed");
    fixture.gh().set_view("Example/OldName", repository_json("Example/PublicTools", "PUBLIC",
                                                             "Tools for HiddenProject"));

    const RunResult result = fixture.run(fixture.arguments({"--json", "--verbose"}));

    EXPECT_EQ(result.exit_code, 1);
    EXPECT_EQ(result.standard_error,
              "[inventory] Example\n"
              "[scan] private-repository:70c07a129356 (private)\n"
              "[scan] Example/PublicDocs (public)\n"
              "[scan] Example/PublicTools (public)\n");
    const auto report = aiformat::common::parse_json(result.standard_output);
    ASSERT_TRUE(report.has_value());
    EXPECT_EQ((*report)["findings"].size(), 5U);
    EXPECT_EQ((*report)["findings"][4].dump(),
              R"({"repository":"Example/PublicTools","surface":"local-tracked-files",)"
              R"("path":"tool.md","line":2,"keywordIds":["engagement-1"]})");
    EXPECT_EQ((*report)["advisoryFindings"][1].dump(),
              R"({"repository":"Example/PublicTools","surface":"local-tracked-files",)"
              R"("path":"tool.md","line":1,"keywordIds":["machine-1"],"kinds":["machine-name"]})");
    EXPECT_EQ((*report)["errors"].dump(), "[]");
    EXPECT_EQ((*report)["skipped"]["publicRepositoriesMissingLocally"].dump(), "[]");
    EXPECT_EQ((*report)["metrics"]["localPublicRepositoriesScanned"], 2);
    EXPECT_FALSE(contains(result.standard_output, "OldName"));
}

// --target-org で、調べる組織を絞る。語は --org のすべての組織の一覧から作る。
TEST(PublicLeakAuditRun, TargetOrganizationLimitsWhatIsScanned) {
    AuditFixture fixture;
    make_repository(fixture.root(), "ws/Thing", "https://github.com/OtherOrg/Thing.git");
    fixture.root().write_file("ws/Thing/a.md", "See PrivateDocs\n");
    track_all(fixture.root(), "ws/Thing");
    const std::array repositories = {repository_json("OtherOrg/Thing", "PUBLIC", "")};
    fixture.gh().set_inventory("OtherOrg", inventory_json(repositories));

    const RunResult result =
        fixture.run(fixture.arguments({"--org", "OtherOrg", "--target-org", "otherorg", "--json"}));

    EXPECT_EQ(result.exit_code, 1);
    const auto report = aiformat::common::parse_json(result.standard_output);
    ASSERT_TRUE(report.has_value());
    EXPECT_EQ((*report)["organizations"].dump(), R"(["Example","OtherOrg"])");
    EXPECT_EQ((*report)["targetOrganizations"].dump(), R"(["otherorg"])");
    EXPECT_EQ((*report)["findings"].dump(),
              R"([{"repository":"OtherOrg/Thing","surface":"local-tracked-files","path":"a.md",)"
              R"("line":1,"keywordIds":["private-repo:4c5226eeeb84"]}])");
    EXPECT_EQ((*report)["metrics"]["localPublicRepositoriesScanned"], 1);
    EXPECT_EQ((*report)["metrics"]["localPrivateRepositoriesScanned"], 0);
}

TEST(PublicLeakAuditRun, FailsWhenTheInventoryCannotBeRead) {
    const AuditFixture fixture;
    const RunResult result =
        fixture.run({"--org", "NoSuchOrg", "--workspace", path_in(fixture.root(), "ws"),
                     "--keywords-file", path_in(fixture.root(), "keywords.json")});

    EXPECT_EQ(result.exit_code, 2);
    EXPECT_EQ(result.standard_output, "");
    EXPECT_EQ(result.standard_error,
              "aiformat-public-leak-audit: gh failed: GraphQL: Could not resolve to a "
              "Repository.\n");
}

TEST(PublicLeakAuditRun, FailsWhenNoKeywordIsAvailable) {
    AuditFixture fixture;
    fixture.gh().set_inventory("Empty", "[]");
    const RunResult result =
        fixture.run({"--org", "Empty", "--workspace", path_in(fixture.root(), "ws")});

    EXPECT_EQ(result.exit_code, 2);
    EXPECT_EQ(result.standard_output, "");
    EXPECT_EQ(result.standard_error,
              "aiformat-public-leak-audit: No keywords available from the local config or "
              "private repository inventory.\n");
}

// 語のファイルが壊れているときの文言に、登録語の値もファイルの場所も出さない。
TEST(PublicLeakAuditRun, BrokenKeywordFileFailsWithoutLeakingValuesOrPaths) {
    const AuditFixture fixture;
    fixture.root().write_file("keywords-dup.json",
                              R"({"keywords":[{"id":"dup","value":"FirstSecretValue"},)"
                              R"({"id":"dup","value":"SecondSecretValue"}]})");
    fixture.root().write_file("keywords-broken.json", R"({"keywords":["UnfinishedSecret")");

    for (const char* file : {"keywords-dup.json", "keywords-broken.json"}) {
        const RunResult result = fixture.run(fixture.arguments({}, file));
        EXPECT_EQ(result.exit_code, 2) << file;
        EXPECT_EQ(result.standard_output, "") << file;
        EXPECT_TRUE(result.standard_error.starts_with("aiformat-public-leak-audit: ")) << file;
        EXPECT_EQ(count_of(result.standard_error, "\n"), 1U) << file;
        for (const char* secret : {"FirstSecretValue", "SecondSecretValue", "UnfinishedSecret"})
            EXPECT_FALSE(contains(result.standard_error, secret)) << file;
        EXPECT_FALSE(contains(result.standard_error, fixture.root().utf8())) << file;
    }
}

TEST(PublicLeakAuditRun, ReportFileThatCannotBeWrittenFailsWithoutAPath) {
    const AuditFixture fixture;
    const RunResult result = fixture.run(
        fixture.arguments({"--output", path_in(fixture.root(), "missing-directory/report.json")}));

    EXPECT_EQ(result.exit_code, 2);
    EXPECT_EQ(result.standard_output, "");
    EXPECT_EQ(result.standard_error, "aiformat-public-leak-audit: Cannot write the report file.\n");
}

TEST(PublicLeakAuditRun, HelpPrintsUsageAndArgumentErrorsExitTwo) {
    const AuditFixture fixture;
    const RunResult help = fixture.run({"--help"});
    EXPECT_EQ(help.exit_code, 0);
    EXPECT_EQ(help.standard_output, std::string(aiformat::public_leak_audit::kUsage) + "\n");
    EXPECT_EQ(help.standard_error, "");

    const RunResult unknown = fixture.run(fixture.arguments({"--bogus"}));
    EXPECT_EQ(unknown.exit_code, 2);
    EXPECT_EQ(unknown.standard_output, "");
    EXPECT_EQ(unknown.standard_error, "aiformat-public-leak-audit: Unknown argument: --bogus\n");
    EXPECT_TRUE(fixture.gh().calls().empty()) << "引数の誤りでは gh を呼ばない";
}

// run_audit を直接呼んだ結果が、レポートの各欄に入っている。
TEST(PublicLeakAuditRun, RunAuditReturnsTheReportAsValues) {
    const AuditFixture fixture;
    const auto options = aiformat::public_leak_audit::parse_arguments(fixture.arguments());
    ASSERT_TRUE(options.has_value()) << options.error().message;
    const ConsoleCapture capture;

    const auto report = aiformat::public_leak_audit::run_audit(
        *options, AuditDependencies{.command_runner = fixture.gh().runner()}, capture.console());

    ASSERT_TRUE(report.has_value()) << report.error().message;
    EXPECT_EQ(report->script, "github-public-leak-audit");
    EXPECT_FALSE(report->gate);
    EXPECT_EQ(report->findings.size(), 4U);
    EXPECT_EQ(report->advisory_findings.size(), 1U);
    EXPECT_TRUE(report->errors.empty());
    EXPECT_EQ(report->public_repositories_missing_locally,
              std::vector<std::string>{"Example/PublicTools"});
    EXPECT_EQ(report->metrics.private_findings_ignored, 1U);
    EXPECT_EQ(report->metrics.keyword_labels_checked, 4U);
    EXPECT_EQ(aiformat::public_leak_audit::audit_exit_code(*report), 1);
    EXPECT_EQ(capture.standard_output(), "") << "verbose でなければ何も書かない";
    EXPECT_EQ(capture.standard_error(), "");
}

// 人が読む形では、場所を出す所見を 100 件までにする (全件は JSON のレポートにある)。
TEST(PublicLeakAuditReport, HumanReportShowsAtMostOneHundredFindings) {
    AuditReport report;
    report.scope = "scope";
    report.organizations = {"Example"};
    report.target_organizations = {"Example"};
    for (std::size_t index = 0; index < 103; ++index) {
        report.findings.push_back(AuditFinding{.repository = "Example/PublicDocs",
                                               .surface = Surface::LocalTrackedFiles,
                                               .path = "file.md",
                                               .line = index + 1,
                                               .keyword_ids = {"first", "second"}});
    }
    const ConsoleCapture capture;
    aiformat::public_leak_audit::print_human_report(report, capture.console());

    const std::string& errors = capture.standard_error();
    EXPECT_TRUE(
        errors.starts_with("FOUND: 103 public private-reference finding(s).\n"
                           "  Example/PublicDocs/file.md:1 [first, second]\n"));
    EXPECT_TRUE(contains(errors, "  Example/PublicDocs/file.md:100 [first, second]\n"));
    EXPECT_FALSE(contains(errors, "file.md:101 "));
    EXPECT_TRUE(errors.ends_with("  ... 3 more; see the local JSON report.\n"));
    EXPECT_EQ(count_of(errors, "\n"), 102U);
    // 種類ごとの件数が無いときは、その行を出さない。
    EXPECT_FALSE(contains(capture.standard_output(), "Findings by category"));
    EXPECT_FALSE(contains(capture.standard_output(), "CLEAN"));
}

TEST(PublicLeakAuditReport, ExitCodePrefersIncompleteOverFindings) {
    AuditReport report;
    EXPECT_EQ(aiformat::public_leak_audit::audit_exit_code(report), 0);
    report.findings.push_back(AuditFinding{.repository = "Example/PublicDocs"});
    EXPECT_EQ(aiformat::public_leak_audit::audit_exit_code(report), 1);
    report.errors.push_back(AuditFailure{.stage = "visibility"});
    EXPECT_EQ(aiformat::public_leak_audit::audit_exit_code(report), 2);
    report.findings.clear();
    EXPECT_EQ(aiformat::public_leak_audit::audit_exit_code(report), 2);
    EXPECT_EQ(aiformat::public_leak_audit::to_string(Surface::Metadata), "metadata");
    EXPECT_EQ(aiformat::public_leak_audit::to_string(Surface::LocalTrackedFiles),
              "local-tracked-files");
}

} // namespace
