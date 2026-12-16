#include "aiformat/common/error.h"
#include "aiformat/leak_app_testing/fixtures.h"
#include "aiformat/public_leak_audit/options.h"
#include "aiformat/testing/temp_directory.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

// aiformat-public-leak-audit の引数の解釈。移行元 (scripts/github-public-leak-audit.mjs の
// parseArguments) にはテストが無い。失敗の文言は Node 版を同じ引数で実行して得たものと同じ。

namespace {

using aiformat::leak_app_testing::contains;
using aiformat::leak_app_testing::path_in;
using aiformat::public_leak_audit::Options;
using aiformat::public_leak_audit::parse_arguments;
using aiformat::testing::TempDirectory;

// 失敗の文言。成功したら空の文字列 (どの文言とも一致しない)。
[[nodiscard]] std::string failure_of(const std::vector<std::string>& arguments) {
    const auto options = parse_arguments(arguments);
    EXPECT_FALSE(options.has_value());
    if (options) return {};
    EXPECT_EQ(options.error().code, aiformat::common::CommonError::InvalidArgument);
    return options.error().message;
}

TEST(PublicLeakAuditOptions, ReadsEveryOption) {
    const TempDirectory root;
    root.make_directory("workspace");
    root.write_file("keywords.json", "{}");

    const auto options = parse_arguments(std::vector<std::string>{
        "--verbose", "--org", "Example", "--json", "--org", "OtherOrg", "--org", "Example",
        "--target-org", "otherorg", "--target-org", "otherorg", "--workspace",
        path_in(root, "workspace") + "/", "--keywords-file", path_in(root, "./keywords.json"),
        "--output", path_in(root, "reports/../report.json")});

    ASSERT_TRUE(options.has_value()) << options.error().message;
    // 重複は除くが、大文字と小文字は書かれたまま。
    EXPECT_EQ(options->organizations, (std::vector<std::string>{"Example", "OtherOrg"}));
    EXPECT_EQ(options->target_organizations, std::vector<std::string>{"otherorg"});
    // パスは絶対パスに直し、`.`・`..`・末尾の区切りを落とす (path.resolve と同じ)。
    EXPECT_EQ(options->workspace_path, path_in(root, "workspace"));
    EXPECT_EQ(options->keywords_file, path_in(root, "keywords.json"));
    EXPECT_EQ(options->output_path, path_in(root, "report.json"));
    EXPECT_TRUE(options->json);
    EXPECT_TRUE(options->verbose);
    EXPECT_FALSE(options->help);
}

TEST(PublicLeakAuditOptions, TargetOrganizationsDefaultToTheInventoryOrganizations) {
    const TempDirectory root;
    const auto options = parse_arguments(std::vector<std::string>{
        "--org", "Example", "--org", "Second", "--workspace", root.utf8()});

    ASSERT_TRUE(options.has_value()) << options.error().message;
    EXPECT_EQ(options->target_organizations, (std::vector<std::string>{"Example", "Second"}));
    EXPECT_FALSE(options->keywords_file.has_value());
    EXPECT_FALSE(options->output_path.has_value());
    EXPECT_FALSE(options->json);
    EXPECT_FALSE(options->verbose);
}

TEST(PublicLeakAuditOptions, HelpNeedsNoOrganizationOrWorkspace) {
    for (const char* flag : {"--help", "-h"}) {
        const auto options = parse_arguments(std::vector<std::string>{flag});
        ASSERT_TRUE(options.has_value()) << options.error().message;
        EXPECT_TRUE(options->help);
    }
    // --help があっても、ほかの引数の誤りは誤りのまま (Node 版と同じ)。
    EXPECT_EQ(failure_of({"--help", "--bogus"}), "Unknown argument: --bogus");
    EXPECT_EQ(failure_of({"--help", "--target-org", "Elsewhere"}),
              "--target-org must also be supplied with --org: Elsewhere");
}

TEST(PublicLeakAuditOptions, RejectsMissingValues) {
    const TempDirectory root;
    const std::string workspace = root.utf8();
    EXPECT_EQ(failure_of({"--org"}), "--org requires an organization name.");
    EXPECT_EQ(failure_of({"--org", "--json"}), "--org requires an organization name.");
    EXPECT_EQ(failure_of({"--org", ""}), "--org requires an organization name.");
    EXPECT_EQ(failure_of({"--org", "Example", "--target-org"}),
              "--target-org requires an organization name.");
    EXPECT_EQ(failure_of({"--org", "Example", "--workspace"}), "--workspace requires a path.");
    EXPECT_EQ(failure_of({"--org", "Example", "--workspace", workspace, "--keywords-file"}),
              "--keywords-file requires a path.");
    EXPECT_EQ(failure_of({"--org", "Example", "--workspace", workspace, "--output", "--json"}),
              "--output requires a path.");
}

TEST(PublicLeakAuditOptions, RejectsUnknownAndIncompleteArguments) {
    const TempDirectory root;
    const std::string workspace = root.utf8();
    EXPECT_EQ(failure_of({}), "At least one --org is required.");
    EXPECT_EQ(failure_of({"--workspace", workspace}), "At least one --org is required.");
    EXPECT_EQ(failure_of({"--org", "Example"}),
              "--workspace is required; repositories are never cloned or downloaded.");
    EXPECT_EQ(failure_of({"--org", "Example", "--workspace", workspace, "--bogus"}),
              "Unknown argument: --bogus");
    EXPECT_EQ(failure_of({"--org", "Example", "--workspace", workspace, "extra"}),
              "Unknown argument: extra");
    EXPECT_EQ(
        failure_of({"--org", "Example", "--workspace", workspace, "--target-org", "OtherOrg"}),
        "--target-org must also be supplied with --org: OtherOrg");
}

// パスが無いときの文言には、そのパスを含めない。
TEST(PublicLeakAuditOptions, MissingPathsFailWithoutEchoingThePath) {
    const TempDirectory root;
    const std::string missing_workspace =
        failure_of({"--org", "Example", "--workspace", path_in(root, "nowhere-workspace")});
    EXPECT_EQ(missing_workspace, "The supplied --workspace path does not exist.");
    EXPECT_FALSE(contains(missing_workspace, "nowhere-workspace"));

    const std::string missing_keywords =
        failure_of({"--org", "Example", "--workspace", root.utf8(), "--keywords-file",
                    path_in(root, "nowhere-keywords.json")});
    EXPECT_EQ(missing_keywords, "The supplied --keywords-file path does not exist.");
    EXPECT_FALSE(contains(missing_keywords, "nowhere-keywords"));
}

TEST(PublicLeakAuditOptions, UsageNamesEveryOption) {
    const std::string_view usage = aiformat::public_leak_audit::kUsage;
    for (const char* option : {"aiformat-public-leak-audit", "--org", "--workspace", "--target-org",
                               "--keywords-file", "--json", "--output", "--verbose"}) {
        EXPECT_TRUE(contains(usage, option)) << option;
    }
    EXPECT_TRUE(usage.starts_with("Usage:\n"));
    EXPECT_FALSE(usage.ends_with("\n"));
}

} // namespace
