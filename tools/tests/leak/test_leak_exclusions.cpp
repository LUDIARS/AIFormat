#include "aiformat/common/text.h"
#include "aiformat/leak/host_identifiers.h"
#include "aiformat/leak/keyword_config.h"
#include "aiformat/leak/leak_exclusions.h"
#include "aiformat/leak/report_json.h"
#include "aiformat/leak/scanner.h"
#include "aiformat/testing/temp_directory.h"
#include "leak_test_helpers.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

// 移行元: scripts/leak-checker/leak-exclusions.test.mjs。各 TEST の上のコメントが元のテスト名。
// 値はすべて架空で、しかも組み立てて作る (ソースに直書きすると、この検査自体が反応する)。

namespace {

// NOLINTNEXTLINE(google-build-using-namespace): テスト対象の名前空間 (§C8.1)
using namespace aiformat::leak;
// NOLINTNEXTLINE(google-build-using-namespace): テストの補助 (§C8.1)
using namespace aiformat::leak::testing;
using aiformat::testing::TempDirectory;

const std::string backslash(1, '\\');
const std::string fake_root = join({"Q:", "Fictional", "Space"}, "/");
const std::string rooted_slash = join({fake_root, "SomeRepo", "src"}, "/");
const std::string rooted_backslash = join({"Q:", "Fictional", "Space", "SomeRepo"}, backslash);
const std::string outside_path = join({"Q:", "Elsewhere", "notes"}, "/");
const std::string outside_home = join({"", "Users", "zz-person", "notes"}, "/");
const std::string fake_ip = join({"10", "20", "30", "40"}, ".");
const std::string fake_machine = join({"zz", "host", "77"}, "-");

[[nodiscard]] std::vector<std::string> roots_of(std::initializer_list<std::string> raw) {
    const auto roots = normalize_workspace_roots(std::vector<std::string>(raw));
    EXPECT_TRUE(roots.has_value());
    return roots ? *roots : std::vector<std::string>{};
}

// "generated report and test paths follow the audit's path rules"
TEST(LeakExclusions, GeneratedReportAndTestPathsFollowTheAuditsPathRules) {
    for (const std::string_view path : {"report/index.md", "pkg/report/summary.json",
                                        "docs/view.html", "out/page.htm", "x/data.html.json"}) {
        EXPECT_TRUE(is_generated_report_path(path)) << path;
    }
    for (const std::string_view path : {"reports/a.md", "src/reporter.mjs", "docs/html-notes.md"}) {
        EXPECT_FALSE(is_generated_report_path(path)) << path;
    }
    const std::string backslash_path = "src" + backslash + "tests" + backslash + "a.mjs";
    for (const std::string_view path :
         {std::string_view{"test/a.mjs"}, std::string_view{"pkg/tests/a.ts"},
          std::string_view{"src/__tests__/a.js"}, std::string_view{"fixtures/a.json"},
          std::string_view{"x/fixture/b.txt"}, std::string_view{"src/a.test.ts"},
          std::string_view{"src/a.spec.js"}, std::string_view{backslash_path}}) {
        EXPECT_TRUE(is_test_path(path)) << path;
    }
    for (const std::string_view path :
         {"src/testing.mjs", "contest/a.md", "src/attest.mjs", "docs/spec/a.md"}) {
        EXPECT_FALSE(is_test_path(path)) << path;
    }
}

// "workspace roots are normalized and broad or malformed roots fail closed"
TEST(LeakExclusions, WorkspaceRootsAreNormalizedAndBroadOrMalformedRootsFailClosed) {
    // normalizeWorkspaceRoots(undefined) → [] に当たるのは、キーが無いときに呼ばないこと
    // (KeywordConfig の既定値)。
    EXPECT_TRUE(KeywordConfig{}.workspace_roots.empty());

    const auto normalized =
        normalize_workspace_roots(std::vector<std::string>{fake_root + "/", rooted_backslash});
    ASSERT_TRUE(normalized.has_value());
    EXPECT_EQ(*normalized, (std::vector<std::string>{
                               aiformat::common::to_lower(fake_root),
                               aiformat::common::to_lower(join({fake_root, "SomeRepo"}, "/"))}));

    expect_failure(workspace_roots_from_json(parse(R"("Q:/x")")), LeakError::InvalidWorkspaceRoots,
                   "must be an array");
    for (const std::string_view bad :
         {R"(["Q:/"])", R"(["/"])", R"(["/Users"])", R"(["relative/path"])", "[42]"}) {
        expect_failure(workspace_roots_from_json(parse(bad)), LeakError::InvalidWorkspaceRoots,
                       "invalid root");
    }
}

// "a line is excluded only when every concrete local path sits under a root"
TEST(LeakExclusions, ALineIsExcludedOnlyWhenEveryConcreteLocalPathSitsUnderARoot) {
    const std::vector<std::string> roots = roots_of({fake_root});
    EXPECT_TRUE(local_paths_all_under_roots("cd " + rooted_slash, roots));
    EXPECT_TRUE(local_paths_all_under_roots(
        "cd " + aiformat::common::to_lower(rooted_backslash) + " && ls", roots));
    EXPECT_FALSE(local_paths_all_under_roots(rooted_slash + " and " + outside_path, roots));
    EXPECT_FALSE(local_paths_all_under_roots(rooted_slash + " and " + outside_home + "/x", roots));
    EXPECT_FALSE(local_paths_all_under_roots(fake_root + "Other/x", roots))
        << "prefix of a sibling folder";
    EXPECT_FALSE(local_paths_all_under_roots("no paths here", roots));
    EXPECT_FALSE(local_paths_all_under_roots("cd " + rooted_slash, {})) << "no roots configured";
}

// "only host-category findings are excluded and the root rule is local-path only"
TEST(LeakExclusions, OnlyHostCategoryFindingsAreExcludedAndTheRootRuleIsLocalPathOnly) {
    const std::vector<std::string> roots = roots_of({fake_root});
    const std::string rooted_line = "cd " + rooted_slash;
    const std::string rooted_line_with_ip = rooted_line + " " + fake_ip;
    const std::string outside_line = "cd " + outside_path;
    EXPECT_TRUE(is_excluded_host_finding(
        {.kind = FindingKind::PrivateIp, .path = "test/a.mjs", .line_text = {}}, roots));
    EXPECT_TRUE(is_excluded_host_finding(
        {.kind = FindingKind::MachineName, .path = "report/a.md", .line_text = {}}, roots));
    EXPECT_FALSE(is_excluded_host_finding(
        {.kind = std::nullopt, .path = "test/a.mjs", .line_text = {}}, roots))
        << "legacy keyword";
    EXPECT_TRUE(is_excluded_host_finding(
        {.kind = FindingKind::LocalPath, .path = "docs/a.md", .line_text = rooted_line}, roots));
    EXPECT_FALSE(is_excluded_host_finding(
        {.kind = FindingKind::PrivateIp, .path = "docs/a.md", .line_text = rooted_line_with_ip},
        roots));
    EXPECT_FALSE(is_excluded_host_finding(
        {.kind = FindingKind::LocalPath, .path = "docs/a.md", .line_text = outside_line}, roots));
}

// "scanDirectory drops excluded host findings but keeps legacy keywords"
TEST(LeakExclusions, ScanDirectoryDropsExcludedHostFindingsButKeepsLegacyKeywords) {
    const TempDirectory root("aiformat-leak-exclusion-");
    root.make_directory("test");
    root.make_directory("docs");
    root.make_directory("report");
    root.write_file("test/hosts.test.mjs", fake_machine + " " + fake_ip + "\nHiddenProject\n");
    root.write_file("report/run.md", fake_ip + "\n");
    root.write_file("docs/runbook.md",
                    "cd " + rooted_slash + "\ncd " + outside_path + "\nip " + fake_ip + "\n");
    Keyword machine = keyword("machine-001", fake_machine);
    machine.category = FindingKind::MachineName;
    const std::vector<Keyword> keywords = {keyword("engagement-1", "hiddenproject"), machine};

    auto findings =
        scan_directory(root.utf8(), keywords,
                       ScanDirectoryConfig{
                           .detectors = enabled_builtin_detectors(),
                           .exclusions = ScanExclusions{.workspace_roots = roots_of({fake_root})}});
    ASSERT_TRUE(findings.has_value()) << findings.error().message;
    std::ranges::stable_sort(*findings, [](const Finding& left, const Finding& right) {
        const int order = aiformat::common::locale_compare(left.file, right.file);
        return order != 0 ? order < 0 : left.line < right.line;
    });
    const std::string serialized = to_text(to_json(*findings));
    EXPECT_EQ(
        serialized,
        R"([{"file":"docs/runbook.md","line":2,"keywordIds":["local-path"],"kinds":["local-path"]},)"
        R"({"file":"docs/runbook.md","line":3,"keywordIds":["private-ip"],"kinds":["private-ip"]},)"
        R"({"file":"test/hosts.test.mjs","line":2,"keywordIds":["engagement-1"]}])");

    const auto without_exclusions = scan_directory(
        root.utf8(), keywords, ScanDirectoryConfig{.detectors = enabled_builtin_detectors()});
    ASSERT_TRUE(without_exclusions.has_value());
    EXPECT_EQ(without_exclusions->size(), 6U) << "exclusions are opt-in for direct callers";
    EXPECT_FALSE(contains(serialized, "Fictional"));
}

// "keyword config reads workspaceRoots and rejects malformed roots"
TEST(LeakExclusions, KeywordConfigReadsWorkspaceRootsAndRejectsMalformedRoots) {
    const TempDirectory root("aiformat-leak-config-");
    const std::string path = root.utf8() + "/keywords.json";
    root.write_file("keywords.json",
                    R"({"keywords": [], "workspaceRoots": [")" + fake_root + R"("]})");
    const auto with_roots = load_keyword_config(path);
    ASSERT_TRUE(with_roots.has_value()) << with_roots.error().message;
    EXPECT_EQ(with_roots->workspace_roots,
              (std::vector<std::string>{aiformat::common::to_lower(fake_root)}));

    root.write_file("keywords.json", R"({"keywords": []})");
    const auto without_roots = load_keyword_config(path);
    ASSERT_TRUE(without_roots.has_value());
    EXPECT_TRUE(without_roots->workspace_roots.empty());

    root.write_file("keywords.json", R"({"keywords": [], "workspaceRoots": ["Q:/"]})");
    expect_failure(load_keyword_config(path), LeakError::InvalidWorkspaceRoots, "invalid root");
}

// ---- ここから下は移行元に無いテスト。正規表現を手書きの照合に置き換えたので、境界を確かめる。
// ----

TEST(LeakExclusionsBoundary, ReportAndTestPathEdges) {
    EXPECT_TRUE(is_generated_report_path("REPORT/a.md")) << "大文字小文字を区別しない";
    EXPECT_TRUE(is_generated_report_path("a/Report/b"));
    EXPECT_TRUE(is_generated_report_path("x.HTML"));
    EXPECT_TRUE(is_generated_report_path("x.HtM"));
    EXPECT_TRUE(is_generated_report_path(".html"));
    EXPECT_FALSE(is_generated_report_path("report")) << "配下のパスだけ (末尾に区切りが要る)";
    EXPECT_FALSE(is_generated_report_path("myreport/a.md"));
    EXPECT_FALSE(is_generated_report_path("x.html.bak"));
    EXPECT_FALSE(is_generated_report_path("x.htmlx"));
    EXPECT_FALSE(is_generated_report_path("x.json"));
    EXPECT_FALSE(is_generated_report_path(""));

    EXPECT_TRUE(is_test_path("Tests/a"));
    EXPECT_TRUE(is_test_path("a/__TESTS__/b"));
    EXPECT_TRUE(is_test_path("a/Fixture/b"));
    EXPECT_TRUE(is_test_path("a.TEST.MJS"));
    EXPECT_TRUE(is_test_path("a.spec.x9"));
    EXPECT_TRUE(is_test_path(".test.a"));
    EXPECT_FALSE(is_test_path("test")) << "末尾に区切りが要る";
    EXPECT_FALSE(is_test_path("a.test")) << "後ろに拡張子が要る";
    EXPECT_FALSE(is_test_path("a.test."));
    EXPECT_FALSE(is_test_path("a.test.m-s")) << "拡張子は英数字だけ";
    EXPECT_FALSE(is_test_path("a.tests.js"));
    EXPECT_FALSE(is_test_path("atest.js"));
    EXPECT_FALSE(is_test_path("a.test.js/b")) << "ファイル名の末尾だけ";
    EXPECT_FALSE(is_test_path("latest/a"));
    EXPECT_FALSE(is_test_path("a/fixturesx/b"));
}

TEST(LeakExclusionsBoundary, WorkspaceRootShapes) {
    const auto valid = normalize_workspace_roots(std::vector<std::string>{
        "  q:" + backslash + backslash + "Fictional" + backslash + "Space" + backslash,
        "/srv/Shared/Work//", "/a/b", "//c/d"});
    ASSERT_TRUE(valid.has_value());
    EXPECT_EQ(*valid,
              (std::vector<std::string>{"q:/fictional/space", "/srv/shared/work", "/a/b", "/c/d"}))
        << "区切りの重複は 1 つにまとめる";
    for (const std::string_view bad : {"", "Q:", "Q:x/y", "/a", "/a/", "a/b/c", "QQ:/a"}) {
        expect_failure(normalize_workspace_roots(std::vector<std::string>{std::string(bad)}),
                       LeakError::InvalidWorkspaceRoots, "invalid root");
    }
    for (const std::string_view bad :
         {"null", "{}", "42", R"([null])", R"([["Q:/a/b"]])", R"([{"root": "Q:/a/b"}])"}) {
        EXPECT_FALSE(workspace_roots_from_json(parse(bad)).has_value()) << bad;
    }
    EXPECT_TRUE(workspace_roots_from_json(parse("[]")).has_value());
}

TEST(LeakExclusionsBoundary, RootRuleLooksAtEveryPathOnTheLine) {
    const std::vector<std::string> roots = roots_of({fake_root, "/srv/shared/work"});
    EXPECT_TRUE(local_paths_all_under_roots(fake_root, roots)) << "ルートそのもの";
    EXPECT_TRUE(local_paths_all_under_roots(fake_root + "/", roots));
    EXPECT_TRUE(
        local_paths_all_under_roots("(" + rooted_slash + ") [" + rooted_slash + "/x]", roots));
    EXPECT_TRUE(local_paths_all_under_roots(
        aiformat::common::to_lower(rooted_slash) + " " + rooted_slash, roots));
    // プレースホルダだけのパスは「具体的なパス」に数えない。具体的なパスが 1
    // つも無ければ除外しない。
    EXPECT_FALSE(local_paths_all_under_roots("Q:/<path>/x", roots));
    EXPECT_TRUE(local_paths_all_under_roots("Q:/<path>/x and " + rooted_slash, roots));
    // ホームのパスはルートの外なので、同じ行にあれば除外しない。
    EXPECT_FALSE(local_paths_all_under_roots(rooted_slash + " " + outside_home + "/", roots));
    EXPECT_FALSE(local_paths_all_under_roots(outside_home + "/x", roots));
    // ドライブだけが違う。
    EXPECT_FALSE(local_paths_all_under_roots("R" + rooted_slash.substr(1), roots));
}

TEST(LeakExclusionsBoundary, KeywordKindIsNeverExcluded) {
    const std::vector<std::string> roots = roots_of({fake_root});
    EXPECT_FALSE(is_excluded_host_finding(
        {.kind = FindingKind::Keyword, .path = "test/a.mjs", .line_text = {}}, roots));
    EXPECT_TRUE(is_excluded_host_finding(
        {.kind = FindingKind::SiteName, .path = "x/a.spec.ts", .line_text = {}}, {}));
    const std::string rooted_line = "cd " + rooted_slash;
    EXPECT_FALSE(is_excluded_host_finding(
        {.kind = FindingKind::LocalPath, .path = "docs/a.md", .line_text = rooted_line}, {}))
        << "ルートの設定が無ければ除外しない";
}

} // namespace
