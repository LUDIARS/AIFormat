#include "aiformat/leak/keyword_config.h"
#include "aiformat/leak_app_testing/fixtures.h"
#include "aiformat/leak_cli/console.h"
#include "aiformat/leak_cli/paths.h"
#include "aiformat/leak_scan/cli.h"
#include "aiformat/testing/temp_directory.h"

#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <utility>
#include <vector>

// aiformat-leak-scan の処理 (aiformat::leak_scan::run) を、プロセスを起動せずに確かめる。
// 移行元の scripts/env-leak-checker.mjs にはこの粒度のテストが無い。期待値は Node
// 版を同じ入力で実行して 得た出力と同じ (プログラム名と、失敗の扱いを除く)。

namespace {

using aiformat::leak_app_testing::contains;
using aiformat::leak_app_testing::path_in;
using aiformat::leak_app_testing::read_text;
using aiformat::leak_cli::ConsoleCapture;
using aiformat::leak_scan::Environment;
using aiformat::testing::TempDirectory;

struct RunResult {
    int exit_code = -1;
    std::string standard_output{};
    std::string standard_error{};
};

[[nodiscard]] RunResult run_cli(const std::vector<std::string>& arguments,
                                const Environment& environment = {}) {
    const ConsoleCapture capture;
    const int exit_code = aiformat::leak_scan::run(arguments, environment, capture.console());
    return RunResult{.exit_code = exit_code,
                     .standard_output = capture.standard_output(),
                     .standard_error = capture.standard_error()};
}

// 検出器に当たる値はソースに直書きしない (部品をつないで作る)。
[[nodiscard]] std::string private_address() { return std::string("10.20.30") + ".40"; }
[[nodiscard]] std::string home_path() { return std::string("/ho") + "me/alice/project"; }

constexpr std::string_view kSecret = "HiddenProject";

// 登録語 3 つ (id つき、種類つき、文字列だけ) と、private-ip を enforce にした語ファイル。
void write_keywords(const TempDirectory& root, std::string_view name = "keywords.json") {
    root.write_file(name, R"({"keywords":[{"id":"engagement-1","value":"HiddenProject"},)"
                          R"({"id":"machine-1","value":"buildbox7","category":"machine-name"},)"
                          R"("legacyterm"],"ignore_patterns":["docs/ignored.md"],)"
                          R"("categories":{"private-ip":"enforce"}})");
}

void write_repository(const TempDirectory& root, std::string_view directory) {
    const std::string base(directory);
    root.make_directory(base + "/.git");
    root.make_directory(base + "/docs");
    root.make_directory(base + "/HiddenProject-dir");
    root.write_file(base + "/README.md", "This line mentions HiddenProject and private details.\n");
    root.write_file(base + "/docs/a.md",
                    "x\nserver at " + private_address() + " here\n   padded legacyterm line   \n");
    root.write_file(base + "/docs/b.md", "path " + home_path() + "/y and buildbox7\n");
    root.write_file(base + "/docs/ignored.md", "HiddenProject in an ignored file\n");
    root.write_file(base + "/HiddenProject-dir/f.txt", "legacyterm\n");
}

TEST(LeakScanCli, ListPrintsIdsAndNeverValues) {
    const TempDirectory root;
    write_keywords(root);
    const RunResult result = run_cli({"list", "--config", path_in(root, "keywords.json")});
    EXPECT_EQ(result.exit_code, 0);
    // 語があるときの 1 行目は、Node 版の console.log("Keywords:", "") と同じく空白で終わる。
    EXPECT_EQ(result.standard_output,
              "Keywords: \n  - engagement-1\n  - machine-1\n  - keyword:dc3c7782757c\n");
    EXPECT_EQ(result.standard_error, "");
}

TEST(LeakScanCli, ListTreatsAMissingKeywordFileAsEmpty) {
    const TempDirectory root;
    const RunResult result = run_cli({"list", "--config", path_in(root, "missing.json")});
    EXPECT_EQ(result.exit_code, 0);
    EXPECT_EQ(result.standard_output, "Keywords: (none)\n");
}

TEST(LeakScanCli, UsesTheDefaultKeywordFileWithoutConfig) {
    const TempDirectory root;
    write_keywords(root, "default.json");
    const RunResult result = run_cli(
        {"list"},
        Environment{.base_directory = {}, .default_config_path = path_in(root, "default.json")});
    EXPECT_EQ(result.exit_code, 0);
    EXPECT_TRUE(contains(result.standard_output, "  - engagement-1\n"));

    // 既定の語ファイルの場所を決められないときは、--config を求めて失敗する。
    const RunResult unknown = run_cli({"list"});
    EXPECT_EQ(unknown.exit_code, 2);
    EXPECT_EQ(unknown.standard_error,
              "aiformat-leak-scan: Cannot locate the default keyword file. Pass --config "
              "<path>.\n");
}

TEST(LeakScanCli, ScansOneRepositoryAndReportsLabelsOnly) {
    const TempDirectory root;
    write_keywords(root);
    write_repository(root, "repository");
    const std::string repository = path_in(root, "repository");
    const RunResult result =
        run_cli({"scan", repository, "--config", path_in(root, "keywords.json")});

    EXPECT_EQ(result.exit_code, 1);
    EXPECT_EQ(result.standard_output,
              "Keyword labels: engagement-1, machine-1, keyword:dc3c7782757c\n"
              "Target: " +
                  repository +
                  "\n"
                  "\n=== repository (5 hits) ===\n"
                  "  [engagement-1]-dir/f.txt:1  [keyword:dc3c7782757c]\n"
                  "  README.md:1  [engagement-1]\n"
                  "  docs/a.md:2  [private-ip]\n"
                  "  docs/a.md:3  [keyword:dc3c7782757c]\n"
                  "  docs/b.md:1  [machine-1] [local-path]\n"
                  "\nTotal: 5 hit(s), 4 gating [keyword=3, local-path=1, machine-name=1, "
                  "private-ip=1]\n");
    EXPECT_EQ(result.standard_error, "");
    // 値そのものも、行の本文も出さない。パスの中の値は id に置き換える。
    EXPECT_FALSE(contains(result.standard_output, kSecret));
    EXPECT_FALSE(contains(result.standard_output, "legacyterm"));
    EXPECT_FALSE(contains(result.standard_output, "buildbox7"));
    EXPECT_FALSE(contains(result.standard_output, "private details"));
    EXPECT_FALSE(contains(result.standard_output, private_address()));
}

TEST(LeakScanCli, ShowContentAddsTheTrimmedLine) {
    const TempDirectory root;
    write_keywords(root);
    write_repository(root, "repository");
    const RunResult result = run_cli({"scan", path_in(root, "repository"), "--show-content",
                                      "--config", path_in(root, "keywords.json")});
    EXPECT_EQ(result.exit_code, 1);
    EXPECT_TRUE(contains(result.standard_output,
                         "  docs/a.md:3  [keyword:dc3c7782757c]\n    padded legacyterm line\n"))
        << result.standard_output;
}

TEST(LeakScanCli, VerboseLogsLabelsDetectorsAndTiming) {
    const TempDirectory root;
    write_keywords(root);
    write_repository(root, "repository");
    const std::string repository = path_in(root, "repository");
    const RunResult result =
        run_cli({"-v", "scan", repository, "--config", path_in(root, "keywords.json")});
    EXPECT_EQ(result.exit_code, 1);
    EXPECT_TRUE(contains(result.standard_output, "[v] Scanning: repository (" + repository + ")\n"))
        << result.standard_output;
    EXPECT_TRUE(contains(result.standard_output,
                         "[v]   keyword labels: engagement-1, machine-1, keyword:dc3c7782757c\n"));
    EXPECT_TRUE(contains(result.standard_output, "[v]   detectors: private-ip, local-path\n"));
    EXPECT_TRUE(contains(result.standard_output, "[v]   repository: 5 hit(s) in "));
    EXPECT_FALSE(contains(result.standard_output, kSecret));

    const RunResult long_flag =
        run_cli({"scan", repository, "--verbose", "--config", path_in(root, "keywords.json")});
    EXPECT_TRUE(contains(long_flag.standard_output, "[v] Scanning: repository ("));
}

// advisory の種類 (既定) だけが当たったときは、件数を出すが終了コードは 0。
TEST(LeakScanCli, AdvisoryFindingsDoNotFailTheScan) {
    const TempDirectory root;
    root.write_file("keywords.json", R"({"keywords":[{"id":"x","value":"never-present-zz"}]})");
    root.make_directory("repository/.git");
    root.write_file("repository/a.md", "server at " + private_address() + " here\n");
    const RunResult result =
        run_cli({"scan", path_in(root, "repository"), "--config", path_in(root, "keywords.json")});
    EXPECT_EQ(result.exit_code, 0);
    EXPECT_TRUE(contains(result.standard_output, "\nTotal: 1 hit(s), 0 gating [private-ip=1]\n"))
        << result.standard_output;
}

TEST(LeakScanCli, CleanRepositoryPrintsATotalWithoutCounts) {
    const TempDirectory root;
    write_keywords(root);
    root.make_directory("repository/.git");
    root.write_file("repository/a.md", "nothing here\n");
    const std::string repository = path_in(root, "repository");
    // 末尾の区切りと `.` は、Node の path.resolve と同じく落とす。
    const RunResult result =
        run_cli({"scan", repository + "/./", "--config", path_in(root, "keywords.json")});
    EXPECT_EQ(result.exit_code, 0);
    EXPECT_EQ(result.standard_output,
              "Keyword labels: engagement-1, machine-1, keyword:dc3c7782757c\n"
              "Target: " +
                  repository + "\n\nTotal: 0 hit(s), 0 gating\n");
}

TEST(LeakScanCli, ScansEveryRepositoryUnderADirectoryInNameOrder) {
    const TempDirectory root;
    write_keywords(root);
    root.make_directory("workspace/zeta/.git");
    root.make_directory("workspace/alpha/.git");
    root.make_directory("workspace/clean/.git");
    root.make_directory("workspace/not-a-repository");
    root.write_file("workspace/zeta/a.md", "HiddenProject\n");
    root.write_file("workspace/alpha/a.md", "legacyterm\nbuildbox7\n");
    root.write_file("workspace/clean/a.md", "nothing\n");
    root.write_file("workspace/not-a-repository/a.md", "HiddenProject\n");
    root.write_file("workspace/file.txt", "HiddenProject\n");
    const std::string workspace = path_in(root, "workspace");

    const RunResult result =
        run_cli({"scan", workspace, "--config", path_in(root, "keywords.json"), "-v"});
    EXPECT_EQ(result.exit_code, 1);
    EXPECT_TRUE(contains(result.standard_output, "Target: 3 repositories in " + workspace + "\n"));
    EXPECT_TRUE(contains(result.standard_output, "[v] Repos: alpha, clean, zeta\n"));
    EXPECT_TRUE(contains(result.standard_output,
                         "\n=== alpha (2 hits) ===\n"
                         "  a.md:1  [keyword:dc3c7782757c]\n"
                         "  a.md:2  [machine-1]\n"));
    EXPECT_TRUE(
        contains(result.standard_output, "\n=== zeta (1 hits) ===\n  a.md:1  [engagement-1]\n"));
    EXPECT_FALSE(contains(result.standard_output, "=== clean"));
    EXPECT_TRUE(contains(result.standard_output,
                         "\nTotal: 3 hit(s), 2 gating across 3 repositories (1 clean) "
                         "[keyword=2, machine-name=1]\n"))
        << result.standard_output;
}

TEST(LeakScanCli, ScansTheBaseDirectoryWhenNoPathIsGiven) {
    const TempDirectory root;
    write_keywords(root);
    root.make_directory("workspace/alpha/.git");
    root.write_file("workspace/alpha/a.md", "HiddenProject\n");
    const std::string config = path_in(root, "keywords.json");

    const RunResult with_base = run_cli(
        {"scan", "--config", config},
        Environment{.base_directory = path_in(root, "workspace"), .default_config_path = {}});
    EXPECT_EQ(with_base.exit_code, 1);
    EXPECT_TRUE(contains(with_base.standard_output, "Target: 1 repositories in "));

    // LUDIARS_BASE が無い・空のときは失敗する (機材に固有の既定の場所は持たない)。
    for (const Environment& environment :
         {Environment{}, Environment{.base_directory = "", .default_config_path = {}}}) {
        const RunResult without_base = run_cli({"scan", "--config", config}, environment);
        EXPECT_EQ(without_base.exit_code, 2);
        EXPECT_EQ(without_base.standard_output, "");
        EXPECT_EQ(without_base.standard_error,
                  "aiformat-leak-scan: LUDIARS_BASE is required when no repository path is "
                  "supplied.\n");
    }
}

TEST(LeakScanCli, ScanWithoutKeywordsExitsZero) {
    const TempDirectory root;
    root.make_directory("repository/.git");
    root.write_file("repository/a.md", "server at " + private_address() + "\n");
    const RunResult result =
        run_cli({"scan", path_in(root, "repository"), "--config", path_in(root, "missing.json")});
    EXPECT_EQ(result.exit_code, 0);
    EXPECT_EQ(result.standard_output, "No keywords registered. Use 'add' to register.\n");
}

TEST(LeakScanCli, ScanFailsWhenTheTargetCannotBeRead) {
    const TempDirectory root;
    write_keywords(root);
    const RunResult result = run_cli(
        {"scan", path_in(root, "does-not-exist"), "--config", path_in(root, "keywords.json")});
    EXPECT_EQ(result.exit_code, 2);
    EXPECT_EQ(result.standard_error, "aiformat-leak-scan: Cannot read the target directory.\n");
    EXPECT_FALSE(contains(result.standard_error, "does-not-exist")) << "失敗の文言にパスを出さない";
}

TEST(LeakScanCli, UnknownCommandPrintsShortUsageAndExitsTwo) {
    const TempDirectory root;
    const RunResult result = run_cli({"bogus", "--config", path_in(root, "missing.json")});
    EXPECT_EQ(result.exit_code, 2);
    EXPECT_EQ(result.standard_output, "Usage: aiformat-leak-scan <scan|list|add|remove> [args]\n");
    EXPECT_EQ(result.standard_error, "");
}

TEST(LeakScanCli, NoCommandPrintsUsageAndExitsZero) {
    const TempDirectory root;
    const std::string config = path_in(root, "missing.json");
    // フラグだけの引数は、コマンドが無いのと同じ。
    for (const std::vector<std::string>& arguments : std::vector<std::vector<std::string>>{
             {"--config", config}, {"--verbose", "--config", config, "--show-content", "-v"}}) {
        const RunResult result = run_cli(arguments);
        EXPECT_EQ(result.exit_code, 0);
        EXPECT_TRUE(result.standard_output.starts_with(
            "Usage: aiformat-leak-scan <scan|list|add|remove> [args]\n  --config <path>"));
    }
}

TEST(LeakScanCli, ConfigRequiresAPath) {
    for (const std::vector<std::string>& arguments : std::vector<std::vector<std::string>>{
             {"list", "--config"}, {"list", "--config", "--verbose"}, {"--config", "", "list"}}) {
        const RunResult result = run_cli(arguments);
        EXPECT_EQ(result.exit_code, 2);
        EXPECT_EQ(result.standard_output, "");
        // この文言は Node 版と同じ (プログラム名を前に付けない)。
        EXPECT_EQ(result.standard_error, "--config requires a path.\n");
    }
}

// --config は最初の 1 つの値を使う。2 つ目以降の --config は捨て、その値は引数として残る。
TEST(LeakScanCli, UsesTheFirstConfigValue) {
    const TempDirectory root;
    write_keywords(root);
    const RunResult result = run_cli({"list", "--config", path_in(root, "keywords.json"),
                                      "--config", path_in(root, "missing.json")});
    EXPECT_EQ(result.exit_code, 0);
    EXPECT_TRUE(contains(result.standard_output, "  - engagement-1\n"));
}

// ---- add / remove

TEST(LeakScanCliKeywords, AddAppendsAPlainStringKeyword) {
    const TempDirectory root;
    const std::string config = path_in(root, "keywords.json");
    const RunResult added = run_cli({"add", "two", "words", "--config", config});
    EXPECT_EQ(added.exit_code, 0);
    EXPECT_EQ(added.standard_output, "Added: \"two words\"\n");
    EXPECT_EQ(read_text(config),
              "{\n"
              "  \"keywords\": [\n"
              "    \"two words\"\n"
              "  ],\n"
              "  \"ignore_patterns\": []\n"
              "}\n");

    const RunResult again = run_cli({"add", "two words", "--config", config});
    EXPECT_EQ(again.exit_code, 0);
    EXPECT_EQ(again.standard_output, "Already exists: \"two words\"\n");
}

TEST(LeakScanCliKeywords, AddWithoutAKeywordIsAUsageError) {
    const TempDirectory root;
    const std::string config = path_in(root, "keywords.json");
    const RunResult result = run_cli({"add", "--config", config});
    EXPECT_EQ(result.exit_code, 1); // Node 版と同じ終了コード
    EXPECT_EQ(result.standard_output, "");
    EXPECT_EQ(result.standard_error, "Usage: add <keyword>\n");
    EXPECT_FALSE(aiformat::leak_cli::path_exists(config));
}

// 書き戻すときに、既にある語・ignore_patterns・categories・workspaceRoots を落とさない。
TEST(LeakScanCliKeywords, AddAndRemoveKeepTheRestOfTheKeywordFile) {
    const TempDirectory root;
    const std::string config = path_in(root, "keywords.json");
    root.write_file("keywords.json",
                    R"({"keywords":["plain",{"id":"engagement-1","value":"HiddenProject",)"
                    R"("match":"token"},{"id":"machine-1","value":"buildbox7",)"
                    R"("category":"machine-name"}],"ignore_patterns":[" docs/x.md ",""],)"
                    R"("categories":{"site-name":"off","private-ip":"enforce",)"
                    R"("local-path":"advisory"},"workspaceRoots":["/srv/Work/Space/"]})");

    const RunResult added = run_cli({"add", "NewTerm", "--config", config});
    EXPECT_EQ(added.exit_code, 0);
    const std::string expected_after_add =
        "{\n"
        "  \"keywords\": [\n"
        "    {\n"
        "      \"id\": \"keyword:a116c9ed46d6\",\n"
        "      \"value\": \"plain\",\n"
        "      \"match\": \"substring\"\n"
        "    },\n"
        "    {\n"
        "      \"id\": \"engagement-1\",\n"
        "      \"value\": \"HiddenProject\",\n"
        "      \"match\": \"token\"\n"
        "    },\n"
        "    {\n"
        "      \"id\": \"machine-1\",\n"
        "      \"value\": \"buildbox7\",\n"
        "      \"match\": \"substring\",\n"
        "      \"category\": \"machine-name\"\n"
        "    },\n"
        "    \"NewTerm\"\n"
        "  ],\n"
        "  \"ignore_patterns\": [\n"
        "    \"docs/x.md\"\n"
        "  ],\n"
        "  \"categories\": {\n"
        "    \"private-ip\": \"enforce\",\n"
        "    \"site-name\": \"off\"\n"
        "  },\n"
        "  \"workspaceRoots\": [\n"
        "    \"/srv/work/space\"\n"
        "  ]\n"
        "}\n";
    EXPECT_EQ(read_text(config), expected_after_add);

    const RunResult removed = run_cli({"remove", "HiddenProject", "--config", config});
    EXPECT_EQ(removed.exit_code, 0);
    EXPECT_EQ(removed.standard_output, "Removed: \"HiddenProject\"\n");
    const std::string after_remove = read_text(config);
    EXPECT_FALSE(contains(after_remove, "HiddenProject"));
    EXPECT_TRUE(contains(after_remove, "\"machine-1\""));
    EXPECT_TRUE(contains(after_remove, "\"site-name\": \"off\""));

    const RunResult missing = run_cli({"remove", "HiddenProject", "--config", config});
    EXPECT_EQ(missing.exit_code, 0);
    EXPECT_EQ(missing.standard_output, "Not found: \"HiddenProject\"\n");
    EXPECT_EQ(read_text(config), after_remove) << "見つからないときは書き戻さない";
}

TEST(LeakScanCliKeywords, AddFailsWithoutAPathWhenTheFileCannotBeWritten) {
    const TempDirectory root;
    const RunResult result =
        run_cli({"add", "term", "--config", path_in(root, "missing-directory/keywords.json")});
    EXPECT_EQ(result.exit_code, 2);
    EXPECT_EQ(result.standard_error,
              "aiformat-leak-scan: Cannot write the keyword configuration.\n");
}

TEST(LeakScanCliKeywords, SerializesAnEmptyConfiguration) {
    const auto serialized = aiformat::leak_scan::serialize_keyword_config({});
    ASSERT_TRUE(serialized.has_value());
    EXPECT_EQ(*serialized, "{\n  \"keywords\": [],\n  \"ignore_patterns\": []\n}\n");
}

// ---- GUI (移していない)

TEST(LeakScanCliGui, ServeAndPortFailAsNotAvailable) {
    const TempDirectory root;
    const std::string config = path_in(root, "missing.json");
    const RunResult serve = run_cli({"serve", "--config", config});
    EXPECT_EQ(serve.exit_code, 2);
    EXPECT_EQ(serve.standard_output, "");
    EXPECT_EQ(serve.standard_error,
              "aiformat-leak-scan: the 'serve' GUI mode is not available in the C++ version. Use "
              "scripts/env-leak-checker.mjs serve.\n");

    for (const std::vector<std::string>& arguments :
         std::vector<std::vector<std::string>>{{"list", "--port", "7700", "--config", config},
                                               {"scan", "--port", "7700", "--config", config},
                                               {"--port", "7700", "--config", config}}) {
        const RunResult result = run_cli(arguments);
        EXPECT_EQ(result.exit_code, 2);
        EXPECT_EQ(result.standard_output, "");
        EXPECT_EQ(result.standard_error,
                  "aiformat-leak-scan: --port belongs to the 'serve' GUI mode, which is not "
                  "available in the C++ version.\n");
    }
}

// add / remove の後ろは登録語なので、--port もそのまま語の一部になる (Node 版と同じ)。
TEST(LeakScanCliGui, PortIsKeywordTextAfterAddAndRemove) {
    const TempDirectory root;
    const std::string config = path_in(root, "keywords.json");
    EXPECT_EQ(run_cli({"add", "--port", "7700", "--config", config}).standard_output,
              "Added: \"--port 7700\"\n");
    EXPECT_EQ(run_cli({"remove", "--port", "7700", "--config", config}).standard_output,
              "Removed: \"--port 7700\"\n");
}

// ---- 登録語の値を出さないこと

// 壊れた語ファイルの失敗の文言は、何番目の語かだけを言い、値を含まない。
TEST(LeakScanCliRedaction, FailureMessagesNeverContainKeywordValues) {
    const TempDirectory root;
    root.make_directory("repository/.git");
    const std::vector<std::pair<std::string, std::string>> broken_files = {
        {R"({"keywords":[{"id":"a","value":"HiddenProject"},{"id":"a","value":"x1"}]})",
         "aiformat-leak-scan: Duplicate keyword id at index 1.\n"},
        {R"({"keywords":[{"id":"about-HiddenProject","value":"HiddenProject"}]})",
         "aiformat-leak-scan: Keyword id at index 0 must not contain a keyword value.\n"},
        {R"({"keywords":[{"id":"a","value":"HiddenProject","match":"HiddenProject"}]})",
         "aiformat-leak-scan: Invalid keyword match at index 0: expected \"substring\" or "
         "\"token\".\n"},
        {R"({"keywords":["HiddenProject", )",
         "aiformat-leak-scan: Invalid keyword configuration: malformed JSON.\n"},
        {R"({"keywords":["HiddenProject"],"categories":{"HiddenProject":"enforce"}})",
         "aiformat-leak-scan: Confidential term categories lists an unknown category.\n"},
    };
    for (const auto& [content, message] : broken_files) {
        root.write_file("keywords.json", content);
        for (const std::string command : {"scan", "list", "add", "remove", "bogus"}) {
            const RunResult result = run_cli({command, path_in(root, "repository"), "--config",
                                              path_in(root, "keywords.json"), "-v"});
            EXPECT_EQ(result.exit_code, 2) << command;
            EXPECT_EQ(result.standard_output, "") << command;
            EXPECT_EQ(result.standard_error, message) << command;
            EXPECT_FALSE(contains(result.standard_error, kSecret)) << command;
        }
        EXPECT_EQ(read_text(path_in(root, "keywords.json")), content)
            << "読めなかった語ファイルを書き換えない";
    }
}

// 値が出るのは、利用者が明示的に求めた --show-content の本文だけ。
TEST(LeakScanCliRedaction, ValuesAppearOnlyWithShowContent) {
    const TempDirectory root;
    write_keywords(root);
    write_repository(root, "repository");
    const std::string repository = path_in(root, "repository");
    const std::string config = path_in(root, "keywords.json");
    for (const std::vector<std::string>& arguments :
         std::vector<std::vector<std::string>>{{"scan", repository, "--config", config},
                                               {"scan", repository, "--config", config, "-v"},
                                               {"list", "--config", config},
                                               {"list", "--config", config, "--verbose"}}) {
        const RunResult result = run_cli(arguments);
        for (const std::string_view secret :
             {kSecret, std::string_view{"legacyterm"}, std::string_view{"buildbox7"}}) {
            EXPECT_FALSE(contains(result.standard_output, secret)) << secret;
            EXPECT_FALSE(contains(result.standard_error, secret)) << secret;
        }
    }
    const RunResult shown = run_cli({"scan", repository, "--config", config, "--show-content"});
    EXPECT_TRUE(contains(shown.standard_output, "    This line mentions HiddenProject and"));
}

} // namespace
