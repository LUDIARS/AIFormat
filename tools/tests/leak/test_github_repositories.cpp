#include "aiformat/common/path_utf8.h"
#include "aiformat/common/process.h"
#include "aiformat/leak/github_repositories.h"
#include "aiformat/leak/report_json.h"
#include "aiformat/testing/temp_directory.h"
#include "leak_test_helpers.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

// 移行元: scripts/leak-checker/github-repositories.test.mjs。各 TEST の上のコメントが元のテスト名。

namespace {

// NOLINTNEXTLINE(google-build-using-namespace): テスト対象の名前空間 (§C8.1)
using namespace aiformat::leak;
// NOLINTNEXTLINE(google-build-using-namespace): テストの補助 (§C8.1)
using namespace aiformat::leak::testing;
using aiformat::testing::TempDirectory;

constexpr std::string_view kPublicDocs = R"({
    "name": "PublicDocs",
    "nameWithOwner": "Example/PublicDocs",
    "visibility": "PUBLIC",
    "url": "https://github.com/Example/PublicDocs",
    "isArchived": false,
    "description": "Public documentation"
})";
constexpr std::string_view kPrivateEngine = R"({
    "name": "PrivateEngine",
    "nameWithOwner": "Example/PrivateEngine",
    "visibility": "PRIVATE",
    "url": "https://github.com/Example/PrivateEngine",
    "isArchived": false,
    "description": "Internal"
})";

[[nodiscard]] std::string inventory_json() {
    return "[" + std::string(kPublicDocs) + "," + std::string(kPrivateEngine) + "]";
}

[[nodiscard]] std::vector<Repository> inventory() {
    const auto parsed = parse_repository_inventory(inventory_json(), "Example");
    EXPECT_TRUE(parsed.has_value());
    return parsed ? *parsed : std::vector<Repository>{};
}

struct RecordedCall {
    std::string command{};
    std::vector<std::string> arguments{};
    CommandOptions options{};
};

[[nodiscard]] CommandRunner recording_runner(std::vector<RecordedCall>& calls,
                                             std::string standard_output) {
    return [&calls, standard_output = std::move(standard_output)](
               std::string_view command, std::span<const std::string> arguments,
               const CommandOptions& options) -> LeakExpected<std::string> {
        calls.push_back(RecordedCall{.command = std::string(command),
                                     .arguments = {arguments.begin(), arguments.end()},
                                     .options = options});
        return standard_output;
    };
}

[[nodiscard]] std::string paths_of(const std::vector<WorkspaceRepository>& repositories) {
    std::string joined;
    for (const WorkspaceRepository& repository : repositories) {
        joined.append(repository.name_with_owner).append("=").append(repository.path).append(";");
    }
    return joined;
}

// "validates repository inventory and normalizes visibility"
TEST(GithubRepositories, ValidatesRepositoryInventoryAndNormalizesVisibility) {
    const auto parsed = parse_repository_inventory(inventory_json(), "Example");
    ASSERT_TRUE(parsed.has_value()) << parsed.error().message;
    EXPECT_EQ((*parsed)[0].visibility, Visibility::Public);
    EXPECT_EQ((*parsed)[1].visibility, Visibility::Private);
    expect_failure(parse_repository_inventory(R"([{"name":"broken"}])", "Example"),
                   LeakError::InvalidRepositoryInventory, "Invalid repository inventory");
}

// "derives redacted labels for private full and bare repository names"
TEST(GithubRepositories, DerivesRedactedLabelsForPrivateFullAndBareRepositoryNames) {
    const auto keywords = derive_private_repository_keywords(inventory());
    ASSERT_TRUE(keywords.has_value());
    std::vector<std::string> values;
    std::string ids;
    for (const Keyword& derived : *keywords) {
        values.push_back(derived.value);
        ids.append(derived.id).append(" ");
    }
    std::ranges::sort(values);
    EXPECT_EQ(values, (std::vector<std::string>{"Example/PrivateEngine", "PrivateEngine"}));
    EXPECT_FALSE(contains(ids, "PrivateEngine"));
}

// "reports public metadata by label without returning the sensitive value"
TEST(GithubRepositories, ReportsPublicMetadataByLabelWithoutReturningTheSensitiveValue) {
    const auto public_repositories = parse_repository_inventory(R"([{
        "name": "PublicDocs",
        "nameWithOwner": "Example/PublicDocs",
        "visibility": "PUBLIC",
        "url": "https://github.com/Example/PublicDocs",
        "isArchived": false,
        "description": "Integrates with PrivateEngine"
    }])",
                                                                "Example");
    ASSERT_TRUE(public_repositories.has_value());
    const std::vector<Keyword> keywords = {keyword("private-repo:123456789abc", "PrivateEngine")};

    const auto findings = scan_public_repository_metadata(*public_repositories, keywords);
    ASSERT_TRUE(findings.has_value()) << findings.error().message;
    ASSERT_EQ(findings->size(), 1U);
    const std::string serialized = to_text(to_json((*findings)[0]));
    EXPECT_EQ(serialized,
              R"({"repository":"Example/PublicDocs","surface":"metadata","field":"description",)"
              R"("keywordIds":["private-repo:123456789abc"]})");
    EXPECT_FALSE(contains(serialized, "PrivateEngine"));
}

// "lists only git-tracked paths from NUL-delimited output"
TEST(GithubRepositories, ListsOnlyGitTrackedPathsFromNulDelimitedOutput) {
    std::vector<RecordedCall> calls;
    const auto files =
        list_tracked_files("C:/workspace/PublicDocs",
                           recording_runner(calls, std::string("README.md\0docs/design.md\0", 25)));
    ASSERT_TRUE(files.has_value());
    EXPECT_EQ(*files, (std::vector<std::string>{"README.md", "docs/design.md"}));
    ASSERT_EQ(calls.size(), 1U);
    EXPECT_EQ(calls[0].arguments, (std::vector<std::string>{"ls-files", "-z"}));
    EXPECT_EQ(calls[0].command, "git");
    EXPECT_EQ(calls[0].options.working_directory, "C:/workspace/PublicDocs");
    EXPECT_EQ(calls[0].options.timeout, std::chrono::seconds{30});
}

// "resolves renamed repository metadata through gh without fetching source"
TEST(GithubRepositories, ResolvesRenamedRepositoryMetadataThroughGhWithoutFetchingSource) {
    std::vector<RecordedCall> calls;
    const auto repository =
        view_repository("Example/OldName", recording_runner(calls, std::string(kPublicDocs)));
    ASSERT_TRUE(repository.has_value()) << repository.error().message;
    ASSERT_TRUE(repository->has_value());
    EXPECT_EQ((*repository)->name_with_owner, "Example/PublicDocs");
    EXPECT_EQ((*repository)->visibility, Visibility::Public);
    ASSERT_EQ(calls.size(), 1U);
    EXPECT_EQ(calls[0].command, "gh");
    EXPECT_EQ(calls[0].arguments,
              (std::vector<std::string>{
                  "repo", "view", "Example/OldName", "--json",
                  "name,nameWithOwner,visibility,url,isArchived,isEmpty,description"}));
}

// "parses HTTPS and SSH GitHub remotes"
TEST(GithubRepositories, ParsesHttpsAndSshGitHubRemotes) {
    EXPECT_EQ(parse_github_repository_name("https://github.com/Example/PublicDocs.git"),
              "Example/PublicDocs");
    EXPECT_EQ(parse_github_repository_name("git@github.com:Example/PublicDocs.git"),
              "Example/PublicDocs");
    EXPECT_EQ(parse_github_repository_name("https://gitlab.com/a/b.git"), std::nullopt);
}

// "returns every local checkout of the same repository, canonical directory first"
// (1 つだけ選ぶと、もう片方の checkout にしか無い流出が監査から丸ごと外れる。)
TEST(GithubRepositories, ReturnsEveryLocalCheckoutOfTheSameRepositoryCanonicalDirectoryFirst) {
    const std::vector<WorkspaceRepository> workspace = {
        {.name_with_owner = "Example/PublicDocs", .path = "C:/workspace/PublicDocs-feature"},
        {.name_with_owner = "Example/PublicDocs", .path = "C:/workspace/PublicDocs"},
        {.name_with_owner = "Example/Other", .path = "C:/workspace/Other"},
    };
    EXPECT_EQ(paths_of(select_workspace_repositories(inventory()[0], workspace)),
              "Example/PublicDocs=C:/workspace/PublicDocs;Example/PublicDocs=C:/workspace/"
              "PublicDocs-feature;");
}

// "returns nothing when the repository has no local checkout"
TEST(GithubRepositories, ReturnsNothingWhenTheRepositoryHasNoLocalCheckout) {
    EXPECT_TRUE(select_workspace_repositories(inventory()[0], {}).empty());
}

// ---- ここから下は移行元に無いテスト。 ----

// ハッシュのラベルと id は Node 版と同じ値になる (Node 22 で同じ関数を実行した結果)。
TEST(GithubRepositoriesParity, LabelsAndIdsEqualTheNodeImplementation) {
    EXPECT_EQ(*redacted_repository_label("Example/PrivateEngine"),
              "private-repository:8328b9b18e0e");
    EXPECT_EQ(*redacted_repository_label("example/privateengine"),
              "private-repository:8328b9b18e0e")
        << "大文字小文字が違っても同じラベル";

    const std::vector<Repository> repositories = {
        {.name = "PrivateEngine",
         .name_with_owner = "Example/PrivateEngine",
         .visibility = Visibility::Private},
        {.name = "Other",
         .name_with_owner = "example/privateengine",
         .visibility = Visibility::Internal},
        {.name = "Pub", .name_with_owner = "Example/Pub", .visibility = Visibility::Public},
    };
    const auto keywords = derive_private_repository_keywords(repositories);
    ASSERT_TRUE(keywords.has_value());
    // 小文字にして同じ値は 1 つにまとめ、最初に現れた綴りを残す。公開リポジトリからは作らない。
    ASSERT_EQ(keywords->size(), 3U);
    EXPECT_EQ((*keywords)[0].id, "private-repo:8328b9b18e0e");
    EXPECT_EQ((*keywords)[0].value, "Example/PrivateEngine");
    EXPECT_EQ((*keywords)[1].id, "private-repo:9eb2b0d40202");
    EXPECT_EQ((*keywords)[1].value, "PrivateEngine");
    EXPECT_EQ((*keywords)[2].id, "private-repo:d9298a10d1b0");
    EXPECT_EQ((*keywords)[2].value, "Other");
    for (const Keyword& derived : *keywords) EXPECT_EQ(derived.match, KeywordMatch::Token);
}

// gh の出力 (外部由来の入力) の崩れた形。文言は Node 版と同じ。
TEST(GithubRepositoriesParity, RejectsMalformedInventories) {
    const auto message_of = [](std::string_view text) {
        const auto parsed = parse_repository_inventory(text, "Example");
        EXPECT_FALSE(parsed.has_value());
        return parsed.has_value() ? std::string() : parsed.error().message;
    };
    EXPECT_EQ(message_of(""), "Invalid repository inventory for Example: malformed JSON.");
    EXPECT_EQ(message_of("[{"), "Invalid repository inventory for Example: malformed JSON.");
    EXPECT_EQ(message_of("{}"), "Invalid repository inventory for Example: expected an array.");
    EXPECT_EQ(message_of("[1]"), "Invalid repository inventory for Example: expected an object.");
    EXPECT_EQ(message_of("[null]"),
              "Invalid repository inventory for Example: expected an object.");
    EXPECT_EQ(message_of("[[]]"), "Invalid repository inventory for Example: expected an object.");
    EXPECT_EQ(message_of(R"([{"name":"broken"}])"),
              "Invalid repository inventory for Example: visibility must be a non-empty string.");
    EXPECT_EQ(message_of(R"([{"visibility":"  "}])"),
              "Invalid repository inventory for Example: visibility must be a non-empty string.");
    EXPECT_EQ(message_of(R"([{"visibility":"Secret"}])"),
              R"(Invalid repository inventory for Example: unsupported visibility "secret".)");
    EXPECT_EQ(message_of(R"([{"visibility":"public"}])"),
              "Invalid repository inventory for Example: name must be a non-empty string.");
    EXPECT_EQ(
        message_of(R"([{"visibility":"public","name":"a"}])"),
        "Invalid repository inventory for Example: nameWithOwner must be a non-empty string.");
    EXPECT_EQ(message_of(R"([{"visibility":"public","name":"a","nameWithOwner":"o/a","url":7}])"),
              "Invalid repository inventory for Example: url must be a non-empty string.");
}

TEST(GithubRepositoriesParity, NormalizesInventoryFields) {
    const auto parsed = parse_repository_inventory(R"([{
        "visibility": " Internal ", "name": " a ", "nameWithOwner": " o/a ", "url": " https://example.invalid/o/a ",
        "isArchived": true, "isEmpty": "yes", "description": null
    }, {
        "visibility": "public", "name": "b", "nameWithOwner": "o/b", "url": "u", "isEmpty": true, "description": " kept "
    }])",
                                                   "Example");
    ASSERT_TRUE(parsed.has_value()) << parsed.error().message;
    const Repository& first = (*parsed)[0];
    EXPECT_EQ(first.visibility, Visibility::Internal);
    EXPECT_EQ(first.name, "a");
    EXPECT_EQ(first.name_with_owner, "o/a");
    EXPECT_EQ(first.url, "https://example.invalid/o/a");
    EXPECT_TRUE(first.is_archived);
    EXPECT_FALSE(first.is_empty) << "true そのものだけを真にする";
    EXPECT_EQ(first.description, "");
    const Repository& second = (*parsed)[1];
    EXPECT_FALSE(second.is_archived);
    EXPECT_TRUE(second.is_empty);
    EXPECT_EQ(second.description, " kept ") << "説明は前後の空白を落とさない";
    EXPECT_TRUE(parse_repository_inventory("[]", "Example")->empty());
}

TEST(GithubRepositoriesParity, ListsOrganizationRepositoriesThroughGh) {
    std::vector<RecordedCall> calls;
    const auto repositories =
        list_organization_repositories("  Example  ", recording_runner(calls, inventory_json()));
    ASSERT_TRUE(repositories.has_value()) << repositories.error().message;
    EXPECT_EQ(repositories->size(), 2U);
    ASSERT_EQ(calls.size(), 1U);
    EXPECT_EQ(calls[0].command, "gh");
    EXPECT_EQ(calls[0].arguments,
              (std::vector<std::string>{
                  "repo", "list", "Example", "--limit", "1000", "--json",
                  "name,nameWithOwner,visibility,url,isArchived,isEmpty,description"}));
    EXPECT_EQ(calls[0].options.timeout, std::chrono::seconds{120});

    std::vector<RecordedCall> unused;
    expect_failure(list_organization_repositories("   ", recording_runner(unused, "[]")),
                   LeakError::InvalidArgument, "Organization must be a non-empty string.");
    EXPECT_TRUE(unused.empty()) << "引数が正しくないときは gh を起動しない";
    expect_failure(list_organization_repositories("Example", recording_runner(unused, "not json")),
                   LeakError::InvalidRepositoryInventory,
                   "Invalid repository inventory for Example: malformed JSON.");
}

TEST(GithubRepositoriesParity, ViewRepositoryEdgeCases) {
    std::vector<RecordedCall> calls;
    expect_failure(view_repository("  ", recording_runner(calls, "{}")), LeakError::InvalidArgument,
                   "Repository name must be a non-empty string.");
    // gh が何も出さなかったときは、失敗ではなく「無い」。
    const auto empty = view_repository("Example/Gone", recording_runner(calls, ""));
    ASSERT_TRUE(empty.has_value());
    EXPECT_FALSE(empty->has_value());
    // 失敗の文言の組織名は、owner/name の owner の部分。
    expect_failure(
        view_repository("Example/Broken", recording_runner(calls, R"({"name":"x"})")),
        LeakError::InvalidRepositoryInventory,
        "Invalid repository inventory for Example: visibility must be a non-empty string.");
}

TEST(GithubRepositoriesParity, MetadataScanRules) {
    const std::vector<Repository> repositories = {
        {.name = "PrivateEngine-docs",
         .name_with_owner = "Example/PrivateEngine-docs",
         .visibility = Visibility::Public,
         .description = "Docs for the privateengine and PrivateEngineX"},
        {.name = "Hidden",
         .name_with_owner = "Example/Hidden",
         .visibility = Visibility::Private,
         .description = "PrivateEngine"},
        {.name = "Plain",
         .name_with_owner = "Example/Plain",
         .visibility = Visibility::Public,
         .description = ""},
    };
    const std::vector<Keyword> keywords = {keyword("repo-1", "PrivateEngine", KeywordMatch::Token),
                                           keyword("sub-1", "enginex")};
    const auto findings = scan_public_repository_metadata(repositories, keywords);
    ASSERT_TRUE(findings.has_value()) << findings.error().message;
    ASSERT_EQ(findings->size(), 2U);
    // 公開リポジトリの名前に登録語が入っているときは、名前も伏せる。非公開のリポジトリは調べない。
    EXPECT_EQ(
        to_text(to_json((*findings)[0])),
        R"({"repository":"Example/[repo-1]-docs","surface":"metadata","field":"name","keywordIds":["repo-1"]})");
    EXPECT_EQ(to_text(to_json((*findings)[1])),
              R"({"repository":"Example/[repo-1]-docs","surface":"metadata","field":"description",)"
              R"("keywordIds":["repo-1","sub-1"]})");

    // 何も当たらなければ、語の検証もしない (Node 版と同じ)。当たったときは検証して失敗にする。
    const std::vector<Keyword> duplicated = {keyword("same", "zz-no-hit-1"),
                                             keyword("same", "zz-no-hit-2")};
    EXPECT_TRUE(scan_public_repository_metadata(repositories, duplicated).has_value());
    const std::vector<Keyword> duplicated_hit = {keyword("same", "docs"),
                                                 keyword("same", "zz-no-hit-2")};
    expect_failure(scan_public_repository_metadata(repositories, duplicated_hit),
                   LeakError::InvalidKeywordConfig, "Duplicate keyword id");
    // 空の語 (検証を通らない) が token 一致で来ても、止まらずに終わる (Node 版は終わらない)。
    // 語の境界に空の一致が無ければ所見なし、あれば語の検証で失敗になる。
    const std::vector<Keyword> empty_token = {keyword("e", "", KeywordMatch::Token)};
    const auto without_gap = scan_public_repository_metadata(repositories, empty_token);
    ASSERT_TRUE(without_gap.has_value());
    EXPECT_TRUE(without_gap->empty());
    const std::vector<Repository> with_gap = {{.name = "Plain",
                                               .name_with_owner = "Example/Plain",
                                               .visibility = Visibility::Public,
                                               .description = "a  b"}};
    expect_failure(scan_public_repository_metadata(with_gap, empty_token),
                   LeakError::InvalidKeywordConfig, "keyword");
}

TEST(GithubRepositoriesParity, TrackedFileListEdges) {
    std::vector<RecordedCall> calls;
    EXPECT_TRUE(list_tracked_files("/repo", recording_runner(calls, ""))->empty());
    EXPECT_EQ(*list_tracked_files("/repo", recording_runner(calls, std::string("a\0\0b c\0d", 8))),
              (std::vector<std::string>{"a", "b c", "d"}));
    const CommandRunner failing = [](std::string_view, std::span<const std::string>,
                                     const CommandOptions&) -> LeakExpected<std::string> {
        return make_failure(LeakError::CommandFailed, "git failed: exit 128");
    };
    expect_failure(list_tracked_files("/repo", failing), LeakError::CommandFailed,
                   "git failed: exit 128");
}

// 元の正規表現を手書きの照合に置き換えたので、境界を確かめる。
TEST(GithubRepositoriesParity, RemoteUrlShapes) {
    const auto name = [](std::string_view remote) {
        return parse_github_repository_name(remote).value_or("(none)");
    };
    EXPECT_EQ(name("https://github.com/Example/PublicDocs"), "Example/PublicDocs");
    EXPECT_EQ(name("  https://github.com/Example/PublicDocs.git\n"), "Example/PublicDocs")
        << "前後の空白を落とす";
    EXPECT_EQ(name("HTTPS://GitHub.COM/Example/PublicDocs.GIT"), "Example/PublicDocs")
        << "大文字小文字を区別しない";
    EXPECT_EQ(name("https://github.com/Example/a.git.git"), "Example/a.git")
        << ".git は 1 つだけ落とす";
    EXPECT_EQ(name("https://github.com/Example/.git"), "Example/.git")
        << "名前が空になるなら落とさない";
    EXPECT_EQ(name("https://github.com/Example/a.b"), "Example/a.b");
    EXPECT_EQ(name("https://github.com/Example/PublicDocs/"), "(none)") << "末尾の区切り";
    EXPECT_EQ(name("https://github.com/Example/a/b"), "(none)") << "https の名前は区切りを含まない";
    EXPECT_EQ(name("https://github.com/Example"), "(none)");
    EXPECT_EQ(name("https://github.com//a"), "(none)");
    EXPECT_EQ(name("https://github.com/Example/"), "(none)");
    EXPECT_EQ(name("http://github.com/Example/a"), "(none)") << "http は対象外";
    EXPECT_EQ(name("https://github.com.evil.example/Example/a"), "(none)");
    EXPECT_EQ(name("https://x.github.com/Example/a"), "(none)");
    EXPECT_EQ(name("xhttps://github.com/Example/a"), "(none)");
    EXPECT_EQ(name("git@github.com:Example/PublicDocs"), "Example/PublicDocs");
    EXPECT_EQ(name("git@github.com:Example/group/sub.git"), "Example/group/sub")
        << "ssh の名前は区切りを含んでよい";
    EXPECT_EQ(name("git@github.com:Example/a\nb"), "(none)") << "名前は改行をまたがない";
    EXPECT_EQ(name("git@github.com:/a"), "(none)");
    EXPECT_EQ(name("git@github.com:Example"), "(none)");
    EXPECT_EQ(name("ssh://git@github.com/Example/a.git"), "(none)");
    EXPECT_EQ(name("git@gitlab.com:Example/a.git"), "(none)");
    EXPECT_EQ(name(""), "(none)");
}

TEST(GithubRepositoriesParity, SelectsCheckoutsIgnoringCase) {
    const Repository repository = {.name = "PublicDocs",
                                   .name_with_owner = "Example/PublicDocs",
                                   .visibility = Visibility::Public};
    const std::vector<WorkspaceRepository> workspace = {
        {.name_with_owner = "example/publicdocs", .path = "/w/zeta"},
        {.name_with_owner = "EXAMPLE/PUBLICDOCS", .path = "/w/b/publicdocs"},
        {.name_with_owner = "Example/PublicDocs", .path = "/w/alpha"},
        {.name_with_owner = "Example/PublicDocs", .path = "/w/a/PublicDocs/"},
        {.name_with_owner = "Example/PublicDocs2", .path = "/w/PublicDocs"},
    };
    // ディレクトリ名が一致するもの (大文字小文字を区別しない) を先に、それぞれパスの順に並べる。
    EXPECT_EQ(paths_of(select_workspace_repositories(repository, workspace)),
              "Example/PublicDocs=/w/a/PublicDocs/;EXAMPLE/PUBLICDOCS=/w/b/publicdocs;"
              "Example/PublicDocs=/w/alpha;example/publicdocs=/w/zeta;");
}

// run_command の契約 (Node 版の runCommand と同じ文言)。git が入っている前提。
TEST(RunCommand, ReturnsStdoutAndReportsFailures) {
    const TempDirectory directory;
    const std::vector<std::string> version = {"--version"};
    const auto output =
        run_command("git", version, CommandOptions{.working_directory = directory.utf8()});
    ASSERT_TRUE(output.has_value()) << output.error().message;
    EXPECT_TRUE(output->starts_with("git version "));
    // 作業ディレクトリを省くと、現在の作業ディレクトリで動く。
    EXPECT_TRUE(run_command("git", version).has_value());

    // 0 以外で終わったら "<command> failed: <stderr>"。
    const std::vector<std::string> bad_option = {"--aiformat-no-such-option"};
    const auto failed =
        run_command("git", bad_option, CommandOptions{.working_directory = directory.utf8()});
    ASSERT_FALSE(failed.has_value());
    EXPECT_EQ(failed.error().code, LeakError::CommandFailed);
    EXPECT_TRUE(failed.error().message.starts_with("git failed: ")) << failed.error().message;
    EXPECT_GT(failed.error().message.size(), std::string_view{"git failed: "}.size());

    // 起動できなければ "Cannot start <command>: <理由>"。
    const auto missing = run_command("aiformat-program-that-does-not-exist", {},
                                     CommandOptions{.working_directory = directory.utf8()});
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().code, LeakError::CommandStartFailed);
    EXPECT_TRUE(
        missing.error().message.starts_with("Cannot start aiformat-program-that-does-not-exist: "));
}

// 実際のディレクトリと git で、ワークスペースの checkout を列挙する。
TEST(ListWorkspaceRepositories, FindsCheckoutsWithAGitHubOrigin) {
    const TempDirectory workspace;
    const auto git = [&](std::string_view directory, const std::vector<std::string>& arguments) {
        const auto result = aiformat::common::run_process(
            "git", arguments,
            aiformat::common::ProcessOptions{.working_directory =
                                                 workspace.utf8() + "/" + std::string(directory)});
        ASSERT_TRUE(result.has_value());
        ASSERT_EQ(result->exit_code, 0) << result->standard_error;
    };
    for (const std::string_view directory :
         {"docs", "renamed-checkout", "gitlab", "no-origin", "plain", ".hidden"}) {
        workspace.make_directory(directory);
    }
    workspace.write_file("file.txt", "not a directory");
    git("docs", {"init"});
    git("docs", {"remote", "add", "origin", "https://github.com/Example/PublicDocs.git"});
    git("renamed-checkout", {"init"});
    git("renamed-checkout", {"remote", "add", "origin", "git@github.com:Example/PublicDocs.git"});
    git("gitlab", {"init"});
    git("gitlab", {"remote", "add", "origin", "https://gitlab.com/Example/Other.git"});
    git("no-origin", {"init"});
    git(".hidden", {"init"});
    git(".hidden", {"remote", "add", "origin", "https://github.com/Example/Hidden.git"});

    const auto repositories = list_workspace_repositories(workspace.utf8());
    ASSERT_TRUE(repositories.has_value()) << repositories.error().message;
    // GitHub を指す origin を持つものだけ。`.` で始まるディレクトリ、origin の無いもの、git
    // でないものは飛ばす。
    ASSERT_EQ(repositories->size(), 2U);
    EXPECT_EQ((*repositories)[0].name_with_owner, "Example/PublicDocs");
    EXPECT_TRUE((*repositories)[0].path.ends_with("docs"));
    EXPECT_EQ((*repositories)[1].name_with_owner, "Example/PublicDocs");
    EXPECT_TRUE((*repositories)[1].path.ends_with("renamed-checkout"));

    // ワークスペースそのものがリポジトリなら、それも候補になる。
    const auto as_workspace = list_workspace_repositories(workspace.utf8() + "/docs/");
    ASSERT_TRUE(as_workspace.has_value());
    ASSERT_EQ(as_workspace->size(), 1U);
    EXPECT_TRUE(as_workspace->front().path.ends_with("docs")) << "末尾の区切りを落とす";

    const auto missing = list_workspace_repositories(workspace.utf8() + "/does-not-exist");
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().code, LeakError::WorkspaceReadFailed);
    EXPECT_FALSE(contains(missing.error().message, "does-not-exist"))
        << "失敗の文言にパスを出さない";
}

} // namespace
