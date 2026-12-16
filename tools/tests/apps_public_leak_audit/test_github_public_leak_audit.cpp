#include "aiformat/common/json.h"
#include "aiformat/leak/error.h"
#include "aiformat/leak/github_repositories.h"
#include "aiformat/leak/host_identifiers.h"
#include "aiformat/leak/scanner.h"
#include "aiformat/leak_app_testing/fixtures.h"
#include "aiformat/public_leak_audit/audit.h"

#include <gtest/gtest.h>

#include <array>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// 移行元: scripts/github-public-leak-audit.test.mjs。各 TEST の上のコメントが元のテスト名。

namespace {

using aiformat::leak::Detector;
using aiformat::leak::Finding;
using aiformat::leak::FindingKind;
using aiformat::leak::Keyword;
using aiformat::leak::LeakExpected;
using aiformat::leak::Repository;
using aiformat::leak::ScanDirectoryConfig;
using aiformat::leak::Visibility;
using aiformat::leak::WorkspaceRepository;
using aiformat::leak_app_testing::contains;
using aiformat::public_leak_audit::AuditFailure;
using aiformat::public_leak_audit::AuditFinding;
using aiformat::public_leak_audit::CheckoutScanConfig;
using aiformat::public_leak_audit::Surface;

// 元のテストの localFinding。
[[nodiscard]] Finding local_finding() {
    return Finding{.file = "docs/reference.md",
                   .line = 7,
                   .keyword_ids = {"private-repo:123456789abc"},
                   .kinds = {},
                   .content = {}};
}

[[nodiscard]] Repository public_docs() {
    return Repository{.name = "PublicDocs",
                      .name_with_owner = "Example/PublicDocs",
                      .visibility = Visibility::Public};
}

[[nodiscard]] Repository private_docs() {
    return Repository{.name = "PrivateDocs",
                      .name_with_owner = "Example/PrivateDocs",
                      .visibility = Visibility::Private};
}

// 元のテストの "C:\\workspace" と "C:/workspace"。PC のフルパスの形をソースに直書きしない。
[[nodiscard]] std::string windows_workspace(std::string_view separator) {
    return std::string("C:").append(separator).append("workspace");
}

[[nodiscard]] std::string dump(const aiformat::common::Json& json) { return json.dump(); }

// "retains labelled locations only for public repositories"
TEST(GithubPublicLeakAudit, RetainsLabelledLocationsOnlyForPublicRepositories) {
    const std::array findings = {local_finding()};
    const auto classified =
        aiformat::public_leak_audit::classify_repository_findings(public_docs(), findings);

    ASSERT_TRUE(classified.has_value()) << classified.error().message;
    EXPECT_EQ(classified->private_findings_ignored, 0U);
    ASSERT_EQ(classified->public_findings.size(), 1U);
    const AuditFinding& finding = classified->public_findings.front();
    EXPECT_EQ(finding.repository, "Example/PublicDocs");
    EXPECT_EQ(finding.surface, Surface::LocalTrackedFiles);
    EXPECT_EQ(finding.path, "docs/reference.md");
    EXPECT_EQ(finding.line, 7U);
    EXPECT_EQ(finding.keyword_ids, std::vector<std::string>{"private-repo:123456789abc"});
    EXPECT_TRUE(finding.kinds.empty());
    // 元のテストの deepEqual が見ていた形 (キーの並びと、kinds が無いこと)。
    EXPECT_EQ(dump(aiformat::public_leak_audit::to_json(finding)),
              R"({"repository":"Example/PublicDocs","surface":"local-tracked-files",)"
              R"("path":"docs/reference.md","line":7,"keywordIds":["private-repo:123456789abc"]})");
}

// "discards private repository locations and labels"
TEST(GithubPublicLeakAudit, DiscardsPrivateRepositoryLocationsAndLabels) {
    const std::array findings = {local_finding()};
    const auto classified =
        aiformat::public_leak_audit::classify_repository_findings(private_docs(), findings);

    ASSERT_TRUE(classified.has_value()) << classified.error().message;
    // 場所もラベルも残らない (件数だけになる) ので、名前や id を運ぶものが無い。
    EXPECT_TRUE(classified->public_findings.empty());
    EXPECT_EQ(classified->private_findings_ignored, 1U);
}

// "redacts non-public repository names and error details"
TEST(GithubPublicLeakAudit, RedactsNonPublicRepositoryNamesAndErrorDetails) {
    const Repository repository = private_docs();
    const auto reference = aiformat::public_leak_audit::repository_audit_reference(repository);
    const auto audit_error = aiformat::public_leak_audit::create_repository_audit_error(
        "local-scan", repository,
        "Cannot read " + windows_workspace("\\") + "\\PrivateDocs\\secret.txt");

    ASSERT_TRUE(reference.has_value()) << reference.error().message;
    ASSERT_TRUE(audit_error.has_value()) << audit_error.error().message;
    // 元の式: /^private-repository:[0-9a-f]{12}$/
    const std::string_view prefix = "private-repository:";
    ASSERT_TRUE(reference->starts_with(prefix)) << *reference;
    const std::string_view digest = std::string_view(*reference).substr(prefix.size());
    EXPECT_EQ(digest.size(), 12U);
    EXPECT_EQ(digest.find_first_not_of("0123456789abcdef"), std::string_view::npos);

    const std::string serialized = *reference + "\n" + audit_error->stage + "\n" +
                                   audit_error->repository + "\n" + audit_error->message;
    EXPECT_FALSE(contains(serialized, "PrivateDocs"));
    EXPECT_FALSE(contains(serialized, "secret.txt"));
    EXPECT_EQ(audit_error->repository, *reference);
}

// "retains public repository names and useful error details"
TEST(GithubPublicLeakAudit, RetainsPublicRepositoryNamesAndUsefulErrorDetails) {
    const auto audit_error = aiformat::public_leak_audit::create_repository_audit_error(
        "local-scan", public_docs(), "Cannot read docs/reference.md");

    ASSERT_TRUE(audit_error.has_value()) << audit_error.error().message;
    EXPECT_EQ(audit_error->stage, "local-scan");
    EXPECT_EQ(audit_error->repository, "Example/PublicDocs");
    EXPECT_EQ(audit_error->message, "Cannot read docs/reference.md");
}

// "redacts local checkout roots from public repository errors"
TEST(GithubPublicLeakAudit, RedactsLocalCheckoutRootsFromPublicRepositoryErrors) {
    const std::string local_path = windows_workspace("\\") + "\\PublicDocs";
    const std::array private_paths = {local_path};
    const auto audit_error = aiformat::public_leak_audit::create_repository_audit_error(
        "local-scan", public_docs(), "Cannot read " + local_path + "\\docs\\reference.md", {},
        private_paths);

    ASSERT_TRUE(audit_error.has_value()) << audit_error.error().message;
    EXPECT_FALSE(contains(audit_error->message, local_path));
    EXPECT_EQ(audit_error->message, "Cannot read [local-path]\\docs\\reference.md");
}

// "opens the gate only when findings and errors are both empty"
TEST(GithubPublicLeakAudit, OpensTheGateOnlyWhenFindingsAndErrorsAreBothEmpty) {
    const std::array findings = {AuditFinding{.repository = "Example/PublicDocs",
                                              .surface = Surface::LocalTrackedFiles,
                                              .path = "docs/reference.md",
                                              .line = 7,
                                              .keyword_ids = {"private-repo:123456789abc"}}};
    const std::array errors = {AuditFailure{
        .stage = "local-scan", .repository = "Example/PublicDocs", .message = "scan failed"}};

    EXPECT_TRUE(aiformat::public_leak_audit::is_audit_clean({}, {}));
    EXPECT_FALSE(aiformat::public_leak_audit::is_audit_clean(findings, {}));
    EXPECT_FALSE(aiformat::public_leak_audit::is_audit_clean({}, errors));
}

// "scans every checkout of a repository"
TEST(GithubPublicLeakAudit, ScansEveryCheckoutOfARepository) {
    const Repository repository = public_docs();
    const std::string workspace = windows_workspace("/");
    const std::array workspace_repositories = {
        WorkspaceRepository{.name_with_owner = repository.name_with_owner,
                            .path = workspace + "/PublicDocs-feature"},
        WorkspaceRepository{.name_with_owner = repository.name_with_owner,
                            .path = workspace + "/PublicDocs"},
    };
    std::vector<std::string> scanned_paths;
    const CheckoutScanConfig config{
        .read_tracked_files = [](std::string_view) -> LeakExpected<std::vector<std::string>> {
            return std::vector<std::string>{"docs/reference.md"};
        },
        .scan_tracked_files =
            [&scanned_paths](std::string_view path, std::span<const Keyword>,
                             const ScanDirectoryConfig&) -> LeakExpected<std::vector<Finding>> {
            scanned_paths.emplace_back(path);
            return std::vector<Finding>{local_finding()};
        },
    };

    const auto result = aiformat::public_leak_audit::scan_repository_checkouts(
        repository, workspace_repositories, {}, config);

    ASSERT_TRUE(result.has_value()) << result.error().message;
    // ディレクトリ名がリポジトリ名と同じ checkout が先。
    EXPECT_EQ(scanned_paths, (std::vector<std::string>{workspace + "/PublicDocs",
                                                       workspace + "/PublicDocs-feature"}));
    EXPECT_EQ(result->public_findings.size(), 2U);
    EXPECT_EQ(result->local_public_repositories_scanned, 2U);
    EXPECT_TRUE(result->errors.empty());
}

// "fails a checkout scan closed without hiding successful checkout findings"
TEST(GithubPublicLeakAudit, FailsACheckoutScanClosedWithoutHidingSuccessfulCheckoutFindings) {
    const Repository repository = public_docs();
    const std::string workspace = windows_workspace("/");
    const std::array workspace_repositories = {
        WorkspaceRepository{.name_with_owner = repository.name_with_owner,
                            .path = workspace + "/PublicDocs"},
        WorkspaceRepository{.name_with_owner = repository.name_with_owner,
                            .path = workspace + "/PublicDocs-feature"},
    };
    const CheckoutScanConfig config{
        .read_tracked_files = [](std::string_view path) -> LeakExpected<std::vector<std::string>> {
            if (path.ends_with("-feature")) {
                return aiformat::leak::make_failure(aiformat::leak::LeakError::CommandFailed,
                                                    "cannot read checkout");
            }
            return std::vector<std::string>{"docs/reference.md"};
        },
        .scan_tracked_files = [](std::string_view, std::span<const Keyword>,
                                 const ScanDirectoryConfig&) -> LeakExpected<std::vector<Finding>> {
            return std::vector<Finding>{local_finding()};
        },
    };

    const auto result = aiformat::public_leak_audit::scan_repository_checkouts(
        repository, workspace_repositories, {}, config);

    ASSERT_TRUE(result.has_value()) << result.error().message;
    EXPECT_EQ(result->public_findings.size(), 1U);
    EXPECT_EQ(result->local_public_repositories_scanned, 1U);
    ASSERT_EQ(result->errors.size(), 1U);
    EXPECT_EQ(result->errors.front().stage, "local-scan");
    EXPECT_EQ(result->errors.front().repository, "Example/PublicDocs");
    EXPECT_EQ(result->errors.front().message, "cannot read checkout");
}

// "passes built-in detectors to the scan and keeps the kinds of public findings"
TEST(GithubPublicLeakAudit, PassesBuiltInDetectorsToTheScanAndKeepsTheKindsOfPublicFindings) {
    const Repository repository = public_docs();
    const std::array workspace_repositories = {WorkspaceRepository{
        .name_with_owner = repository.name_with_owner, .path = "workspace/PublicDocs"}};
    std::vector<Detector> received;
    std::vector<std::string> received_files;
    bool received_strict = false;
    const CheckoutScanConfig config{
        .detectors = {Detector{.id = "private-ip", .kind = FindingKind::PrivateIp}},
        .read_tracked_files = [](std::string_view) -> LeakExpected<std::vector<std::string>> {
            return std::vector<std::string>{"docs/runbook.md"};
        },
        .scan_tracked_files =
            [&](std::string_view, std::span<const Keyword>,
                const ScanDirectoryConfig& scan_config) -> LeakExpected<std::vector<Finding>> {
            received = scan_config.detectors;
            received_files = scan_config.relative_files.value_or(std::vector<std::string>{});
            received_strict = scan_config.strict;
            return std::vector<Finding>{Finding{.file = "docs/runbook.md",
                                                .line = 3,
                                                .keyword_ids = {"private-ip"},
                                                .kinds = {FindingKind::PrivateIp},
                                                .content = {}}};
        },
    };

    const auto result = aiformat::public_leak_audit::scan_repository_checkouts(
        repository, workspace_repositories, {}, config);

    ASSERT_TRUE(result.has_value()) << result.error().message;
    ASSERT_EQ(received.size(), 1U);
    EXPECT_EQ(received.front().id, "private-ip");
    EXPECT_EQ(received.front().kind, FindingKind::PrivateIp);
    // 走査は git ls-files の結果だけを、読めないものを失敗として調べる。
    EXPECT_EQ(received_files, std::vector<std::string>{"docs/runbook.md"});
    EXPECT_TRUE(received_strict);
    ASSERT_EQ(result->public_findings.size(), 1U);
    EXPECT_EQ(dump(aiformat::public_leak_audit::to_json(result->public_findings.front())),
              R"({"repository":"Example/PublicDocs","surface":"local-tracked-files",)"
              R"("path":"docs/runbook.md","line":3,"keywordIds":["private-ip"],)"
              R"("kinds":["private-ip"]})");
}

// ここから下は元のテストに無い確認。

// 公開でないリポジトリの checkout は、件数だけを数える。読めなかったときの文言も固定のものにする。
TEST(GithubPublicLeakAuditCheckouts, CountsPrivateCheckoutsWithoutKeepingLocations) {
    const Repository repository = private_docs();
    const std::array workspace_repositories = {
        WorkspaceRepository{.name_with_owner = repository.name_with_owner,
                            .path = "workspace/PrivateDocs"},
        WorkspaceRepository{.name_with_owner = repository.name_with_owner,
                            .path = "workspace/PrivateDocs-broken"},
        WorkspaceRepository{.name_with_owner = "Example/Other", .path = "workspace/Other"},
    };
    std::vector<std::string> observed;
    const CheckoutScanConfig config{
        .read_tracked_files = [](std::string_view path) -> LeakExpected<std::vector<std::string>> {
            if (path.ends_with("-broken")) {
                return aiformat::leak::make_failure(aiformat::leak::LeakError::CommandFailed,
                                                    "fatal: workspace/PrivateDocs-broken");
            }
            return std::vector<std::string>{"docs/reference.md"};
        },
        .scan_tracked_files = [](std::string_view, std::span<const Keyword>,
                                 const ScanDirectoryConfig&) -> LeakExpected<std::vector<Finding>> {
            return std::vector<Finding>{local_finding(), local_finding()};
        },
        .on_scan =
            [&observed](const Repository& scanned) { observed.push_back(scanned.name_with_owner); },
    };

    const auto result = aiformat::public_leak_audit::scan_repository_checkouts(
        repository, workspace_repositories, {}, config);

    ASSERT_TRUE(result.has_value()) << result.error().message;
    EXPECT_TRUE(result->public_findings.empty());
    EXPECT_EQ(result->private_findings_ignored, 2U);
    EXPECT_EQ(result->local_private_repositories_scanned, 1U);
    EXPECT_EQ(result->local_public_repositories_scanned, 0U);
    EXPECT_EQ(observed.size(), 2U) << "ほかのリポジトリの checkout は読まない";
    ASSERT_EQ(result->errors.size(), 1U);
    EXPECT_EQ(result->errors.front().message,
              "Repository details suppressed because visibility is not confirmed public.");
    EXPECT_FALSE(contains(result->errors.front().repository, "PrivateDocs"));
}

// 公開リポジトリの所見と失敗の文言に登録語の値が混ざっても、id に置き換える。
TEST(GithubPublicLeakAuditRedaction, ReplacesKeywordValuesInPathsNamesAndMessages) {
    const std::array keywords = {Keyword{.id = "engagement-1", .value = "HiddenProject"}};
    const Repository repository{.name = "HiddenProject-site",
                                .name_with_owner = "Example/HiddenProject-site",
                                .visibility = Visibility::Public};
    const std::array findings = {Finding{.file = "docs/HiddenProject/plan.md",
                                         .line = 2,
                                         .keyword_ids = {"engagement-1"},
                                         .kinds = {},
                                         .content = {}}};

    const auto classified =
        aiformat::public_leak_audit::classify_repository_findings(repository, findings, keywords);
    const auto reference =
        aiformat::public_leak_audit::repository_audit_reference(repository, keywords);
    const auto audit_error = aiformat::public_leak_audit::create_repository_audit_error(
        "local-scan", repository, "Cannot read docs/HiddenProject/plan.md", keywords);

    ASSERT_TRUE(classified.has_value()) << classified.error().message;
    ASSERT_TRUE(reference.has_value()) << reference.error().message;
    ASSERT_TRUE(audit_error.has_value()) << audit_error.error().message;
    ASSERT_EQ(classified->public_findings.size(), 1U);
    const std::string serialized =
        dump(aiformat::public_leak_audit::to_json(classified->public_findings.front())) +
        *reference + audit_error->repository + audit_error->message;
    EXPECT_FALSE(contains(serialized, "HiddenProject")) << "a keyword value reached the output";
    EXPECT_TRUE(contains(*reference, "engagement-1")) << *reference;
    EXPECT_TRUE(contains(audit_error->message, "engagement-1")) << audit_error->message;
}

} // namespace
