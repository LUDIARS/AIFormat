#include "aiformat/leak/category_policy.h"
#include "aiformat/leak/keyword_config.h"
#include "aiformat/leak/report_json.h"
#include "aiformat/leak/scanner.h"
#include "aiformat/testing/temp_directory.h"
#include "leak_test_helpers.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

// 移行元: scripts/leak-checker/category-policy.test.mjs。各 TEST の上のコメントが元のテスト名。
// 架空の値を組み立てて使う (このリポジトリ自身で検査が反応しないように)。

namespace {

// NOLINTNEXTLINE(google-build-using-namespace): テスト対象の名前空間 (§C8.1)
using namespace aiformat::leak;
// NOLINTNEXTLINE(google-build-using-namespace): テストの補助 (§C8.1)
using namespace aiformat::leak::testing;
using aiformat::testing::TempDirectory;

const std::string fake_ip = join({"10", "20", "30", "40"}, ".");
const std::string fake_path = join({"Q:", "Fictional", "Place"}, "/");
const std::string fake_machine = join({"zz", "host", "77"}, "-");

[[nodiscard]] std::vector<Finding> scan_text(const std::vector<Keyword>& keywords,
                                             std::string_view path, std::string_view content) {
    const auto scanner =
        TextScanner::create(keywords, TextScannerConfig{.detectors = active_detectors()});
    EXPECT_TRUE(scanner.has_value());
    if (!scanner) return {};
    const auto findings = scanner->scan(path, content);
    EXPECT_TRUE(findings.has_value());
    return findings ? *findings : std::vector<Finding>{};
}

// "reports detector hits by kind and id without the matched value"
TEST(CategoryPolicy, ReportsDetectorHitsByKindAndIdWithoutTheMatchedValue) {
    Keyword machine = keyword("machine-001", fake_machine);
    machine.category = FindingKind::MachineName;
    const std::vector<Finding> findings =
        scan_text({machine}, "docs/runbook.md",
                  "ssh " + fake_machine + " " + fake_ip + "\ncd " + fake_path + "\nplain");
    const std::string serialized = to_text(to_json(findings));
    EXPECT_EQ(
        serialized,
        R"([{"file":"docs/runbook.md","line":1,"keywordIds":["machine-001","private-ip"],)"
        R"("kinds":["machine-name","private-ip"]},)"
        R"({"file":"docs/runbook.md","line":2,"keywordIds":["local-path"],"kinds":["local-path"]}])");
    for (const std::string_view value : {std::string_view{fake_ip}, std::string_view{fake_machine},
                                         std::string_view{"Fictional"}}) {
        EXPECT_FALSE(contains(serialized, value));
    }
}

// "legacy keyword findings keep their shape and stay gating; new kinds default to advisory"
TEST(CategoryPolicy, LegacyKeywordFindingsKeepTheirShapeAndStayGatingNewKindsDefaultToAdvisory) {
    const std::vector<Finding> findings =
        scan_text({keyword("product-001", "SecretTitle")}, "a.md", "SecretTitle\nhost " + fake_ip);
    ASSERT_EQ(findings.size(), 2U);
    const Finding& legacy = findings[0];
    const Finding& detected = findings[1];
    EXPECT_EQ(to_text(to_json(legacy)), R"({"file":"a.md","line":1,"keywordIds":["product-001"]})");

    const PartitionedFindings partitioned = partition_findings(findings);
    EXPECT_EQ(to_text(to_json(partitioned.enforced)),
              to_text(to_json(std::vector<Finding>{legacy})));
    EXPECT_EQ(to_text(to_json(partitioned.advisory)),
              to_text(to_json(std::vector<Finding>{detected})));

    const PartitionedFindings enforced_ip = partition_findings(
        std::vector<Finding>{detected}, CategoryModes{.private_ip = CategoryMode::Enforce});
    EXPECT_EQ(to_text(to_json(enforced_ip.enforced)),
              to_text(to_json(std::vector<Finding>{detected})));
    EXPECT_TRUE(enforced_ip.advisory.empty());
}

// "off removes a kind from scanning"
TEST(CategoryPolicy, OffRemovesAKindFromScanning) {
    const std::vector<Detector> detectors =
        active_detectors(CategoryModes{.local_path = CategoryMode::Off});
    ASSERT_EQ(detectors.size(), 1U);
    EXPECT_EQ(detectors[0].id, "private-ip");

    Keyword site = keyword("a", "x1");
    site.category = FindingKind::SiteName;
    const std::vector<Keyword> keywords = {site, keyword("b", "x2")};
    const std::vector<Keyword> active =
        active_keywords(keywords, CategoryModes{.site_name = CategoryMode::Off});
    ASSERT_EQ(active.size(), 1U);
    EXPECT_EQ(active[0].id, "b");
}

// "counts findings by kind and by repository"
TEST(CategoryPolicy, CountsFindingsByKindAndByRepository) {
    const std::vector<FindingKind> ip_and_path = {FindingKind::PrivateIp, FindingKind::LocalPath};
    const std::vector<FindingKind> path_only = {FindingKind::LocalPath};
    const std::vector<CountedFindingView> findings = {
        {.repository = "Org/B", .kinds = ip_and_path},
        {.repository = "Org/A", .kinds = path_only},
        {.repository = "Org/A", .kinds = {}},
    };
    // 鍵の並びも Node 版と同じ (種類の名前の順)。
    EXPECT_EQ(to_text(to_json(count_by_kind(findings))),
              R"({"keyword":1,"local-path":2,"private-ip":1})");
    // リポジトリは名前の順、種類は最初に現れた順。
    EXPECT_EQ(to_text(to_json(count_by_repository_and_kind(findings))),
              R"({"Org/A":{"local-path":1,"keyword":1},"Org/B":{"private-ip":1,"local-path":1}})");
}

// "the keyword config carries categories and rejects unknown ones"
TEST(CategoryPolicy, TheKeywordConfigCarriesCategoriesAndRejectsUnknownOnes) {
    const TempDirectory directory("leak-category-");
    directory.write_file("good.json", R"({
        "keywords": [{"id": "site-001", "value": "zz-site", "category": "site-name"}],
        "categories": {"private-ip": "enforce"}
    })");
    const auto config = load_keyword_config(directory.utf8() + "/good.json");
    ASSERT_TRUE(config.has_value()) << config.error().message;
    EXPECT_EQ(config->keywords[0].category, FindingKind::SiteName);
    EXPECT_EQ(config->categories.private_ip, CategoryMode::Enforce);
    EXPECT_EQ(config->categories.local_path, CategoryMode::Advisory);

    directory.write_file("bad-category.json",
                         R"({"keywords": [{"id": "x", "value": "y", "category": "hostname"}]})");
    expect_failure(load_keyword_config(directory.utf8() + "/bad-category.json"),
                   LeakError::InvalidKeywordConfig, "Invalid keyword category");

    directory.write_file("bad-mode.json",
                         R"({"keywords": [], "categories": {"private-ip": "warn"}})");
    expect_failure(load_keyword_config(directory.utf8() + "/bad-mode.json"),
                   LeakError::InvalidCategories, "advisory, enforce, or off");
}

// ---- ここから下は移行元に無いテスト。 ----

TEST(CategoryPolicyBoundary, FindingKindsDefaultsToKeyword) {
    EXPECT_EQ(finding_kinds(Finding{}), (std::vector<FindingKind>{FindingKind::Keyword}));
    Finding typed;
    typed.kinds = {FindingKind::SiteName, FindingKind::PrivateIp};
    EXPECT_EQ(finding_kinds(typed),
              (std::vector<FindingKind>{FindingKind::SiteName, FindingKind::PrivateIp}));
}

TEST(CategoryPolicyBoundary, EnforcementFollowsTheCategoryModes) {
    EXPECT_TRUE(is_enforced_kind(FindingKind::Keyword));
    EXPECT_TRUE(
        is_enforced_kind(FindingKind::Keyword, CategoryModes{.private_ip = CategoryMode::Off}));
    EXPECT_FALSE(is_enforced_kind(FindingKind::PrivateIp));
    EXPECT_FALSE(is_enforced_kind(FindingKind::MachineName,
                                  CategoryModes{.machine_name = CategoryMode::Off}));
    EXPECT_TRUE(is_enforced_kind(FindingKind::MachineName,
                                 CategoryModes{.machine_name = CategoryMode::Enforce}));

    // 1 行に複数の種類が当たったら、どれか 1 つでも enforce ならゲート側。
    Finding mixed;
    mixed.kinds = {FindingKind::LocalPath, FindingKind::SiteName};
    const std::vector<Finding> findings = {mixed};
    EXPECT_EQ(partition_findings(findings, CategoryModes{.site_name = CategoryMode::Enforce})
                  .enforced.size(),
              1U);
    EXPECT_EQ(partition_findings(findings, CategoryModes{.private_ip = CategoryMode::Enforce})
                  .advisory.size(),
              1U);
    // 従来の語と種類つきの語が同じ行に当たった所見は、常にゲート側。
    mixed.kinds = {FindingKind::Keyword, FindingKind::LocalPath};
    EXPECT_EQ(partition_findings(std::vector<Finding>{mixed}).enforced.size(), 1U);
}

TEST(CategoryPolicyBoundary, CountsFindingsWithoutARepositoryAsUnknown) {
    const std::vector<FindingKind> ip = {FindingKind::PrivateIp};
    const std::vector<CountedFindingView> findings = {
        {.repository = std::nullopt, .kinds = ip},
        {.repository = "Zed/Repo", .kinds = {}},
        {.repository = std::nullopt, .kinds = {}},
    };
    // "(unknown)" は記号で始まるので、英字で始まる名前より前に並ぶ。
    EXPECT_EQ(to_text(to_json(count_by_repository_and_kind(findings))),
              R"json({"(unknown)":{"private-ip":1,"keyword":1},"Zed/Repo":{"keyword":1}})json");
    EXPECT_EQ(to_text(to_json(count_by_kind(std::vector<CountedFindingView>{}))), "{}");
    EXPECT_EQ(to_text(to_json(count_by_kind(std::vector<Finding>{Finding{}, Finding{}}))),
              R"({"keyword":2})");
}

} // namespace
