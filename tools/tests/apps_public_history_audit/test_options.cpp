#include "aiformat/common/error.h"
#include "aiformat/leak_app_testing/fixtures.h"
#include "aiformat/public_history_audit/options.h"
#include "aiformat/testing/temp_directory.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

// aiformat-public-history-audit の引数の解釈。移行元 (scripts/github-public-history-audit.mjs の
// parseArguments と assertOptions) にはテストが無い。失敗の文言は Node
// 版を同じ引数で実行して得たものと同じ。

namespace {

using aiformat::leak_app_testing::contains;
using aiformat::leak_app_testing::path_in;
using aiformat::public_history_audit::check_options;
using aiformat::public_history_audit::Options;
using aiformat::public_history_audit::parse_arguments;
using aiformat::testing::TempDirectory;

[[nodiscard]] std::string parse_failure(const std::vector<std::string>& arguments) {
    const auto options = parse_arguments(arguments);
    EXPECT_FALSE(options.has_value());
    if (options) return {};
    EXPECT_EQ(options.error().code, aiformat::common::CommonError::InvalidArgument);
    return options.error().message;
}

// 引数を読めたあと、check_options が返す失敗の文言。
[[nodiscard]] std::string check_failure(const std::vector<std::string>& arguments) {
    const auto options = parse_arguments(arguments);
    EXPECT_TRUE(options.has_value());
    if (!options) return {};
    const auto checked = check_options(*options);
    EXPECT_FALSE(checked.has_value());
    return checked ? std::string() : checked.error().message;
}

TEST(PublicHistoryAuditOptions, ReadsEveryOption) {
    const TempDirectory root;
    root.make_directory("workspace");
    root.write_file("keywords.json", "{}");

    const auto options = parse_arguments(std::vector<std::string>{
        "--json", "--org", "Example", "--org", "OtherOrg", "--org", "Example", "--workspace",
        path_in(root, "workspace") + "/", "--keywords-file", path_in(root, "./keywords.json"),
        "--output", path_in(root, "reports/../report.json"), "--limit", "25", "--verbose"});

    ASSERT_TRUE(options.has_value()) << options.error().message;
    // --org は書かれた順のまま。重複も除かない (Node 版と同じ)。
    EXPECT_EQ(options->organizations, (std::vector<std::string>{"Example", "OtherOrg", "Example"}));
    EXPECT_EQ(options->workspace_path, path_in(root, "workspace"));
    EXPECT_EQ(options->keywords_file, path_in(root, "keywords.json"));
    EXPECT_EQ(options->output_path, path_in(root, "report.json"));
    EXPECT_EQ(options->limit, 25U);
    EXPECT_TRUE(options->json);
    EXPECT_TRUE(options->verbose);
    EXPECT_FALSE(options->help);
    EXPECT_TRUE(check_options(*options).has_value());
}

TEST(PublicHistoryAuditOptions, DefaultsAndHelp) {
    const auto empty = parse_arguments(std::vector<std::string>{});
    ASSERT_TRUE(empty.has_value()) << empty.error().message;
    EXPECT_TRUE(empty->organizations.empty());
    EXPECT_FALSE(empty->workspace_path.has_value());
    EXPECT_FALSE(empty->keywords_file.has_value());
    EXPECT_FALSE(empty->output_path.has_value());
    EXPECT_EQ(empty->limit, 0U) << "0 は全件";
    EXPECT_FALSE(empty->json);
    EXPECT_FALSE(empty->verbose);
    EXPECT_FALSE(empty->help);

    for (const char* flag : {"--help", "-h"}) {
        const auto help = parse_arguments(std::vector<std::string>{flag});
        ASSERT_TRUE(help.has_value()) << help.error().message;
        EXPECT_TRUE(help->help);
    }
}

TEST(PublicHistoryAuditOptions, RejectsMissingValuesAndUnknownArguments) {
    EXPECT_EQ(parse_failure({"--org"}), "--org requires a value.");
    EXPECT_EQ(parse_failure({"--org", "Example", "--workspace"}), "--workspace requires a value.");
    EXPECT_EQ(parse_failure({"--keywords-file"}), "--keywords-file requires a value.");
    EXPECT_EQ(parse_failure({"--output"}), "--output requires a value.");
    EXPECT_EQ(parse_failure({"--limit"}), "--limit requires a value.");
    EXPECT_EQ(parse_failure({"--bogus"}), "Unknown argument: --bogus");
    EXPECT_EQ(parse_failure({"extra"}), "Unknown argument: extra");
    EXPECT_EQ(parse_failure({"--help", "--bogus"}), "Unknown argument: --bogus");
}

// --limit は 0 以上の整数だけ。Node 版の Number.isSafeInteger と同じ範囲まで受け付ける。
TEST(PublicHistoryAuditOptions, LimitMustBeANonNegativeInteger) {
    for (const char* value : {"-1", "1.5", "abc", "1e3", " 5", "5 ", "+5", "0x10",
                              "9007199254740992", "99999999999999999999999"}) {
        EXPECT_EQ(parse_failure({"--limit", value}), "--limit must be a non-negative integer.")
            << value;
    }
    const auto zero = parse_arguments(std::vector<std::string>{"--limit", "0"});
    ASSERT_TRUE(zero.has_value());
    EXPECT_EQ(zero->limit, 0U);
    const auto largest = parse_arguments(std::vector<std::string>{"--limit", "9007199254740991"});
    ASSERT_TRUE(largest.has_value()) << largest.error().message;
    EXPECT_EQ(largest->limit, std::uint64_t{9007199254740991});
}

TEST(PublicHistoryAuditOptions, CheckOptionsRequiresOrganizationWorkspaceAndKeywordFile) {
    const TempDirectory root;
    root.write_file("keywords.json", "{}");
    const std::string workspace = root.utf8();
    const std::string keywords = path_in(root, "keywords.json");

    EXPECT_EQ(check_failure({}), "At least one --org is required.");
    EXPECT_EQ(check_failure({"--workspace", workspace, "--keywords-file", keywords}),
              "At least one --org is required.");
    EXPECT_EQ(check_failure({"--org", "Example", "--keywords-file", keywords}),
              "--workspace is required.");
    EXPECT_EQ(check_failure({"--org", "Example", "--workspace", workspace}),
              "--keywords-file is required.");
}

// パスが無いときの文言には、そのパスを含めない。
TEST(PublicHistoryAuditOptions, MissingPathsFailWithoutEchoingThePath) {
    const TempDirectory root;
    root.write_file("keywords.json", "{}");

    const std::string missing_workspace =
        check_failure({"--org", "Example", "--workspace", path_in(root, "nowhere-workspace"),
                       "--keywords-file", path_in(root, "keywords.json")});
    EXPECT_FALSE(missing_workspace.empty());
    EXPECT_FALSE(contains(missing_workspace, "nowhere-workspace"));
    EXPECT_FALSE(contains(missing_workspace, root.utf8()));

    const std::string missing_keywords =
        check_failure({"--org", "Example", "--workspace", root.utf8(), "--keywords-file",
                       path_in(root, "nowhere-keywords.json")});
    EXPECT_FALSE(missing_keywords.empty());
    EXPECT_NE(missing_keywords, missing_workspace);
    EXPECT_FALSE(contains(missing_keywords, "nowhere-keywords"));
    EXPECT_FALSE(contains(missing_keywords, root.utf8()));
}

TEST(PublicHistoryAuditOptions, UsageNamesEveryOption) {
    const std::string_view usage = aiformat::public_history_audit::kUsage;
    for (const char* option : {"aiformat-public-history-audit", "--org", "--workspace",
                               "--keywords-file", "--json", "--output", "--limit", "--verbose"}) {
        EXPECT_TRUE(contains(usage, option)) << option;
    }
    EXPECT_TRUE(usage.starts_with("Usage:\n"));
    EXPECT_FALSE(usage.ends_with("\n"));
}

} // namespace
