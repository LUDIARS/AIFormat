#include "aiformat/leak/history_audit.h"
#include "aiformat/leak/report_json.h"
#include "leak_test_helpers.h"

#include <gtest/gtest.h>

#include <map>
#include <string>
#include <vector>

// 移行元: scripts/leak-checker/history-audit.test.mjs。各 TEST の上のコメントが元のテスト名。
// 元の 9 件目 "rejects partial or unsafe history limits" (--limit の読み取り)
// は引数の解釈のテストなので、 tests/common/test_arguments.cpp の
// ParseNonNegativeInteger.RejectsPartialOrUnsafeHistoryLimits に移してある。

namespace {

// NOLINTNEXTLINE(google-build-using-namespace): テスト対象の名前空間 (§C8.1)
using namespace aiformat::leak;
// NOLINTNEXTLINE(google-build-using-namespace): テストの補助 (§C8.1)
using namespace aiformat::leak::testing;

const std::vector<Keyword> sample_keywords = {keyword("product-001", "SecretTitle")};
const Repository public_repository = {
    .name = "Docs", .name_with_owner = "Example/Docs", .visibility = Visibility::Public};
const Repository private_repository = {
    .name = "Inner", .name_with_owner = "Example/Inner", .visibility = Visibility::Private};

// どの checkout にも同じコミットの並びを返す。
[[nodiscard]] CommitReader fixed_reader(std::vector<Commit> commits) {
    return [commits = std::move(commits)](std::string_view,
                                          std::uint64_t) -> LeakExpected<std::vector<Commit>> {
        return commits;
    };
}

[[nodiscard]] HistoryReport audit(const std::vector<Repository>& repositories,
                                  const std::vector<WorkspaceRepository>& workspace,
                                  const std::vector<Keyword>& keywords, CommitReader reader) {
    const auto report = audit_published_history(
        repositories, workspace, keywords, HistoryAuditConfig{.read_commits = std::move(reader)});
    EXPECT_TRUE(report.has_value()) << (report ? "" : report.error().message);
    return report ? *report : HistoryReport{};
}

// "reports only public repositories"
TEST(HistoryAudit, ReportsOnlyPublicRepositories) {
    const HistoryReport report = audit(
        {public_repository, private_repository},
        {{.name_with_owner = "Example/Docs", .path = "C:/w/Docs"},
         {.name_with_owner = "Example/Inner", .path = "C:/w/Inner"}},
        sample_keywords, fixed_reader({{.commit = "aaa1111", .message = "docs: SecretTitle"}}));
    EXPECT_EQ(report.metrics.public_repositories_scanned, 1U);
    ASSERT_EQ(report.findings.size(), 1U);
    EXPECT_EQ(report.findings[0].repository, "Example/Docs");
    EXPECT_FALSE(report.gate);
}

// "scans every checkout and folds a commit seen in more than one"
// (同じリポの checkout が 2 つあるとき、片方にしか無い流出も拾う。)
TEST(HistoryAudit, ScansEveryCheckoutAndFoldsACommitSeenInMoreThanOne) {
    const std::map<std::string, std::vector<Commit>, std::less<>> by_path = {
        {"C:/w/Docs", {{.commit = "aaa1111", .message = "docs: SecretTitle"}}},
        {"C:/w/Docs-feature",
         {{.commit = "aaa1111", .message = "docs: SecretTitle"},
          {.commit = "bbb2222", .message = "chore: SecretTitle again"}}},
    };
    const CommitReader reader = [&by_path](std::string_view path,
                                           std::uint64_t) -> LeakExpected<std::vector<Commit>> {
        const auto found = by_path.find(path);
        if (found == by_path.end())
            return make_failure(LeakError::CommandFailed, "unexpected path");
        return found->second;
    };
    const HistoryReport report =
        audit({public_repository},
              {{.name_with_owner = "Example/Docs", .path = "C:/w/Docs-feature"},
               {.name_with_owner = "Example/Docs", .path = "C:/w/Docs"}},
              sample_keywords, reader);
    EXPECT_EQ(report.metrics.checkouts_scanned, 2U);
    ASSERT_EQ(report.findings.size(), 2U);
    EXPECT_EQ(report.findings[0].commit, "aaa1111");
    EXPECT_EQ(report.findings[1].commit, "bbb2222");
}

// "passes the gate when no registered word appears"
TEST(HistoryAudit, PassesTheGateWhenNoRegisteredWordAppears) {
    const HistoryReport report = audit(
        {public_repository}, {{.name_with_owner = "Example/Docs", .path = "C:/w/Docs"}},
        sample_keywords, fixed_reader({{.commit = "aaa1111", .message = "chore: bump deps"}}));
    EXPECT_TRUE(report.gate);
    EXPECT_TRUE(report.findings.empty());
}

// "a repository that cannot be read fails the gate as an error"
// (読めなかったリポを黙って通すと「流出なし」と「見ていない」が同じ結果になる。)
TEST(HistoryAudit, ARepositoryThatCannotBeReadFailsTheGateAsAnError) {
    const CommitReader failing = [](std::string_view,
                                    std::uint64_t) -> LeakExpected<std::vector<Commit>> {
        return make_failure(LeakError::CommandFailed, "git failed: SecretTitle ref");
    };
    const HistoryReport report =
        audit({public_repository}, {{.name_with_owner = "Example/Docs", .path = "C:/w/Docs"}},
              sample_keywords, failing);
    EXPECT_TRUE(report.findings.empty());
    ASSERT_EQ(report.errors.size(), 1U);
    EXPECT_EQ(report.errors[0].stage, "history-scan");
    EXPECT_FALSE(report.gate);
    EXPECT_FALSE(contains(report.errors[0].repository, "Docs"));
    EXPECT_FALSE(contains(to_text(to_json(report)), "SecretTitle"));
    EXPECT_EQ(report.errors[0].message, "git failed: [product-001] ref");
}

// "a public repository with no local checkout is not counted as scanned"
TEST(HistoryAudit, APublicRepositoryWithNoLocalCheckoutIsNotCountedAsScanned) {
    bool called = false;
    const CommitReader reader = [&called](std::string_view,
                                          std::uint64_t) -> LeakExpected<std::vector<Commit>> {
        called = true;
        return make_failure(LeakError::Internal, "should not be called");
    };
    const HistoryReport report = audit({public_repository}, {}, sample_keywords, reader);
    EXPECT_FALSE(called);
    EXPECT_EQ(report.metrics.public_repositories_scanned, 0U);
    EXPECT_EQ(report.metrics.checkouts_scanned, 0U);
}

// "redacts keyword values that appear in a public repository name"
TEST(HistoryAudit, RedactsKeywordValuesThatAppearInAPublicRepositoryName) {
    const Repository repository = {.name = "SecretTitle-Docs",
                                   .name_with_owner = "Example/SecretTitle-Docs",
                                   .visibility = Visibility::Public};
    const HistoryReport report = audit(
        {repository},
        {{.name_with_owner = repository.name_with_owner, .path = "C:/w/SecretTitle-Docs"}},
        sample_keywords, fixed_reader({{.commit = "aaa1111", .message = "docs: SecretTitle"}}));
    EXPECT_FALSE(contains(to_text(to_json(report)), "SecretTitle"));
    ASSERT_EQ(report.findings.size(), 1U);
    EXPECT_EQ(report.findings[0].repository, "Example/[product-001]-Docs");
}

// "rejects an empty keyword set instead of returning a false-clean report"
TEST(HistoryAudit, RejectsAnEmptyKeywordSetInsteadOfReturningAFalseCleanReport) {
    const std::vector<Repository> repositories = {public_repository};
    const std::vector<WorkspaceRepository> workspace = {
        {.name_with_owner = "Example/Docs", .path = "C:/w/Docs"}};
    expect_failure(audit_published_history(repositories, workspace, {},
                                           HistoryAuditConfig{.read_commits = fixed_reader({})}),
                   LeakError::InvalidArgument, "At least one keyword");
}

// "uses distinct exit codes for findings and incomplete scans"
TEST(HistoryAudit, UsesDistinctExitCodesForFindingsAndIncompleteScans) {
    HistoryReport report;
    EXPECT_EQ(history_audit_exit_code(report), 0);
    report.findings.push_back(HistoryFinding{});
    EXPECT_EQ(history_audit_exit_code(report), 1);
    report.findings.clear();
    report.errors.push_back(HistoryError{});
    EXPECT_EQ(history_audit_exit_code(report), 2);
    // 所見と読めなかった checkout の両方があるときは、読めなかったほう (2) を優先する。
    report.findings.push_back(HistoryFinding{});
    EXPECT_EQ(history_audit_exit_code(report), 2);
}

// ---- ここから下は移行元に無いテスト。 ----

// レポートの JSON は Node 版 (JSON.stringify(report, null, 2)) と同じキー・同じ並び。
TEST(HistoryAuditBoundary, ReportJsonHasTheNodeShape) {
    const HistoryReport report = audit(
        {public_repository}, {{.name_with_owner = "Example/Docs", .path = "C:/w/Docs"}},
        sample_keywords, fixed_reader({{.commit = "aaa1111", .message = "docs: SecretTitle"}}));
    const auto serialized = aiformat::common::serialize_json(to_json(report));
    ASSERT_TRUE(serialized.has_value());
    EXPECT_EQ(*serialized, R"({
  "script": "github-public-history-audit",
  "gate": false,
  "scope": "commit messages reachable from remote refs of local public repositories",
  "findings": [
    {
      "repository": "Example/Docs",
      "surface": "published-commit-message",
      "commit": "aaa1111",
      "keywordIds": [
        "product-001"
      ]
    }
  ],
  "errors": [],
  "metrics": {
    "publicRepositoriesScanned": 1,
    "checkoutsScanned": 1,
    "findingCount": 1
  }
})");
}

// 読めなかった checkout は、名前ではなくハッシュのラベルで指す。ラベルは Node 版と同じ値。
TEST(HistoryAuditBoundary, ErrorsNameTheRepositoryByItsHashLabel) {
    const Repository repository = {.name = "PrivateEngine",
                                   .name_with_owner = "Example/PrivateEngine",
                                   .visibility = Visibility::Public};
    const CommitReader failing = [](std::string_view,
                                    std::uint64_t) -> LeakExpected<std::vector<Commit>> {
        return make_failure(LeakError::CommandFailed,
                            "git failed: fatal: bad SECRETTITLE object in secrettitle.git");
    };
    const HistoryReport report =
        audit({repository}, {{.name_with_owner = "example/privateengine", .path = "/w/x"}},
              sample_keywords, failing);
    ASSERT_EQ(report.errors.size(), 1U);
    EXPECT_EQ(report.errors[0].repository, "private-repository:8328b9b18e0e");
    EXPECT_EQ(report.errors[0].message,
              "git failed: fatal: bad [product-001] object in [product-001].git");
    EXPECT_EQ(report.metrics.public_repositories_scanned, 1U);
    EXPECT_EQ(report.metrics.checkouts_scanned, 0U) << "読めなかった checkout は数えない";
    EXPECT_EQ(history_audit_exit_code(report), 2);
}

TEST(HistoryAuditBoundary, PassesTheLimitAndReportsProgress) {
    std::vector<std::string> read_paths;
    std::vector<std::uint64_t> limits;
    const CommitReader reader = [&](std::string_view path,
                                    std::uint64_t limit) -> LeakExpected<std::vector<Commit>> {
        read_paths.emplace_back(path);
        limits.push_back(limit);
        return std::vector<Commit>{};
    };
    std::vector<std::string> observed;
    const HistoryScanObserver observer = [&](const Repository& repository,
                                             const WorkspaceRepository& checkout) {
        observed.push_back(repository.name_with_owner + "@" + checkout.path);
    };
    const std::vector<Repository> repositories = {public_repository, private_repository};
    const std::vector<WorkspaceRepository> workspace = {
        {.name_with_owner = "Example/Docs", .path = "/w/zeta"},
        {.name_with_owner = "Example/Docs", .path = "/w/Docs"},
        {.name_with_owner = "Example/Inner", .path = "/w/Inner"}};
    const auto report = audit_published_history(
        repositories, workspace, sample_keywords,
        HistoryAuditConfig{.limit = 7, .read_commits = reader, .on_scan = observer});
    ASSERT_TRUE(report.has_value());
    // ディレクトリ名がリポジトリ名と一致する checkout を先に読む。非公開のリポジトリは読まない。
    EXPECT_EQ(read_paths, (std::vector<std::string>{"/w/Docs", "/w/zeta"}));
    EXPECT_EQ(limits, (std::vector<std::uint64_t>{7, 7}));
    EXPECT_EQ(observed, (std::vector<std::string>{"Example/Docs@/w/Docs", "Example/Docs@/w/zeta"}));
    EXPECT_TRUE(report->gate);
    EXPECT_EQ(report->metrics.finding_count, 0U);
}

TEST(HistoryAuditBoundary, RejectsInvalidKeywordsBeforeReadingAnything) {
    bool called = false;
    const CommitReader reader = [&called](std::string_view,
                                          std::uint64_t) -> LeakExpected<std::vector<Commit>> {
        called = true;
        return std::vector<Commit>{};
    };
    const std::vector<Repository> repositories = {public_repository};
    const std::vector<WorkspaceRepository> workspace = {
        {.name_with_owner = "Example/Docs", .path = "/w/Docs"}};
    const std::vector<Keyword> duplicated = {keyword("same", "one"), keyword("same", "two")};
    expect_failure(audit_published_history(repositories, workspace, duplicated,
                                           HistoryAuditConfig{.read_commits = reader}),
                   LeakError::InvalidKeywordConfig, "Duplicate keyword id");
    EXPECT_FALSE(called);
}

// 同じコミット id でも、リポジトリが違えば別の所見。
TEST(HistoryAuditBoundary, FoldsDuplicatesPerRepository) {
    const Repository other = {
        .name = "Guide", .name_with_owner = "Example/Guide", .visibility = Visibility::Public};
    const HistoryReport report =
        audit({public_repository, other},
              {{.name_with_owner = "Example/Docs", .path = "/w/Docs"},
               {.name_with_owner = "Example/Docs", .path = "/w/Docs-copy"},
               {.name_with_owner = "Example/Guide", .path = "/w/Guide"}},
              sample_keywords, fixed_reader({{.commit = "aaa1111", .message = "SecretTitle"}}));
    ASSERT_EQ(report.findings.size(), 2U);
    EXPECT_EQ(report.findings[0].repository, "Example/Docs");
    EXPECT_EQ(report.findings[1].repository, "Example/Guide");
    EXPECT_EQ(report.metrics.checkouts_scanned, 3U);
    EXPECT_EQ(report.metrics.finding_count, 2U);
    EXPECT_EQ(history_audit_exit_code(report), 1);
}

} // namespace
