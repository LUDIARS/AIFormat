#include "aiformat/common/path_utf8.h"
#include "aiformat/leak/report_json.h"
#include "aiformat/leak/scanner.h"
#include "aiformat/testing/temp_directory.h"
#include "leak_test_helpers.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

// 移行元: scripts/leak-checker/scanner.test.mjs。各 TEST の上のコメントが元のテスト名。

namespace {

// NOLINTNEXTLINE(google-build-using-namespace): テスト対象の名前空間 (§C8.1)
using namespace aiformat::leak;
// NOLINTNEXTLINE(google-build-using-namespace): テストの補助 (§C8.1)
using namespace aiformat::leak::testing;
using aiformat::testing::TempDirectory;

// 走査の結果を 1 行の JSON にする。失敗したときは文言を返して、比較を失敗させる。
[[nodiscard]] std::string scan_to_text(const TempDirectory& root,
                                       const std::vector<Keyword>& keywords,
                                       const ScanDirectoryConfig& config = {}) {
    const auto findings = scan_directory(root.utf8(), keywords, config);
    return findings ? to_text(to_json(*findings)) : "failed: " + findings.error().message;
}

[[nodiscard]] std::string ascii_lower(std::string text) {
    for (char& character : text) {
        if (character >= 'A' && character <= 'Z')
            character = static_cast<char>(character - 'A' + 'a');
    }
    return text;
}

// "finds case-insensitive references without returning values or source content"
TEST(Scanner, FindsCaseInsensitiveReferencesWithoutReturningValuesOrSourceContent) {
    const TempDirectory root("aiformat-leak-scan-");
    root.make_directory("docs");
    root.write_file("docs/design.md", "Uses HiddenProject internally.\n");
    const std::string findings = scan_to_text(root, {keyword("engagement-1", "hiddenproject")});
    EXPECT_EQ(findings, R"([{"file":"docs/design.md","line":1,"keywordIds":["engagement-1"]}])");
    EXPECT_FALSE(contains(findings, "HiddenProject"));
}

// "redacts keyword values embedded in finding paths"
TEST(Scanner, RedactsKeywordValuesEmbeddedInFindingPaths) {
    const TempDirectory root("aiformat-leak-scan-");
    root.make_directory("HiddenProject");
    root.write_file("HiddenProject/design.md", "Uses HiddenProject internally.\n");
    const std::string findings = scan_to_text(root, {keyword("engagement-1", "hiddenproject")});
    EXPECT_EQ(findings,
              R"([{"file":"[engagement-1]/design.md","line":1,"keywordIds":["engagement-1"]}])");
    EXPECT_FALSE(contains(ascii_lower(findings), "hiddenproject"));
}

// "honors ignored directories, binary files, config names, and path patterns"
TEST(Scanner, HonorsIgnoredDirectoriesBinaryFilesConfigNamesAndPathPatterns) {
    const TempDirectory root("aiformat-leak-scan-");
    root.make_directory(".git");
    root.make_directory("docs");
    root.write_file(".git/config", "HiddenProject");
    root.write_file("asset.bin", std::string("\0\x01\x02\x03", 4));
    root.write_file("env-leak-keywords.local.json", "HiddenProject");
    root.write_file("docs/allowed.md", "HiddenProject");
    root.write_file("docs/blocked.md", "HiddenProject");
    const std::string findings =
        scan_to_text(root, {keyword("engagement-1", "HiddenProject")},
                     ScanDirectoryConfig{.ignore_patterns = {"docs/allowed.md"}});
    EXPECT_EQ(findings, R"([{"file":"docs/blocked.md","line":1,"keywordIds":["engagement-1"]}])");
}

// "rejects empty or duplicate keyword identifiers"
TEST(Scanner, RejectsEmptyOrDuplicateKeywordIdentifiers) {
    const TempDirectory root("aiformat-leak-scan-");
    expect_failure(scan_directory(root.utf8(), std::vector<Keyword>{keyword("", "term")}),
                   LeakError::InvalidKeywordConfig, "keyword id");
    expect_failure(scan_directory(root.utf8(), std::vector<Keyword>{keyword("same", "one"),
                                                                    keyword("same", "two")}),
                   LeakError::InvalidKeywordConfig, "Duplicate keyword id");
}

// "can stop at nested repository boundaries"
TEST(Scanner, CanStopAtNestedRepositoryBoundaries) {
    const TempDirectory root("aiformat-leak-scan-");
    root.make_directory("nested/.git");
    root.write_file("root.md", "HiddenProject");
    root.write_file("nested/private.md", "HiddenProject");
    const std::string findings =
        scan_to_text(root, {keyword("engagement-1", "HiddenProject")},
                     ScanDirectoryConfig{.ignore_nested_repositories = true});
    EXPECT_EQ(findings, R"([{"file":"root.md","line":1,"keywordIds":["engagement-1"]}])");
}

// "token matching rejects longer identifiers while allowing punctuation boundaries"
TEST(Scanner, TokenMatchingRejectsLongerIdentifiersWhileAllowingPunctuationBoundaries) {
    const TempDirectory root("aiformat-leak-scan-");
    root.write_file("source.txt", "PrivateEngineAdapter\nUses PrivateEngine.\n");
    const std::string findings =
        scan_to_text(root, {keyword("private-repo:1", "PrivateEngine", KeywordMatch::Token)});
    EXPECT_EQ(findings, R"([{"file":"source.txt","line":2,"keywordIds":["private-repo:1"]}])");
}

// "tracked-file mode skips submodule directory entries"
TEST(Scanner, TrackedFileModeSkipsSubmoduleDirectoryEntries) {
    const TempDirectory root("aiformat-leak-scan-");
    root.make_directory("external-module");
    root.write_file("README.md", "HiddenProject");
    const std::string findings =
        scan_to_text(root, {keyword("engagement-1", "HiddenProject")},
                     ScanDirectoryConfig{
                         .relative_files = std::vector<std::string>{"external-module", "README.md"},
                         .strict = true});
    EXPECT_EQ(findings, R"([{"file":"README.md","line":1,"keywordIds":["engagement-1"]}])");
}

// "tracked-file mode skips files deleted from the working tree"
TEST(Scanner, TrackedFileModeSkipsFilesDeletedFromTheWorkingTree) {
    const TempDirectory root("aiformat-leak-deleted-");
    const std::string findings =
        scan_to_text(root, {keyword("private-1", "HiddenProject")},
                     ScanDirectoryConfig{.relative_files = std::vector<std::string>{"deleted.md"},
                                         .strict = true});
    EXPECT_EQ(findings, "[]");
}

// ---- ここから下は移行元に無いテスト。 ----

[[nodiscard]] std::vector<Finding> scan_text(const std::vector<Keyword>& keywords,
                                             std::string_view content,
                                             TextScannerConfig config = {},
                                             std::string_view path = "a.txt") {
    const auto scanner = TextScanner::create(keywords, std::move(config));
    EXPECT_TRUE(scanner.has_value());
    if (!scanner) return {};
    const auto findings = scanner->scan(path, content);
    EXPECT_TRUE(findings.has_value());
    return findings ? *findings : std::vector<Finding>{};
}

[[nodiscard]] std::vector<std::size_t> lines_of(const std::vector<Finding>& findings) {
    std::vector<std::size_t> lines;
    for (const Finding& finding : findings) lines.push_back(finding.line);
    return lines;
}

// token 一致の境界: 直前と直後が「語の一部になる文字」(Unicode の文字・数字と `_`)
// でない出現だけを数える。
TEST(ScannerBoundary, TokenMatchingUsesUnicodeLettersAndDigits) {
    const std::vector<Keyword> keywords = {keyword("k", "Engine", KeywordMatch::Token)};
    const std::vector<Finding> findings =
        scan_text(keywords,
                  "engine\n"                   // 1: 行の全体
                  "an engine.\n"               // 2: 空白とピリオド
                  "engines\n"                  // 3: 後ろに英字 → 外れ
                  "xengine\n"                  // 4: 前に英字 → 外れ
                  "engine_x\n"                 // 5: `_` は語の一部 → 外れ
                  "engine9\n"                  // 6: 数字は語の一部 → 外れ
                  "(engine)\n"                 // 7: 括弧
                  "日本engine\n"               // 8: 漢字は文字 → 外れ
                  "engineé\n"                  // 9: é は文字 → 外れ
                  "「engine」\n"               // 10: 括弧の記号 → 当たり
                  "engine-engine\n"            // 11: ハイフン → 当たり
                  "xengine engine\n"           // 12: 1 つ目は外れ、2 つ目が当たり
                  "a/engine/b\n"               // 13: 区切り → 当たり
                  "engine\xF0\x9D\x90\x80\n"); // 14: 下の説明
    // 14 行目: U+1D400 (数学用の太字 A) は文字だが BMP の外にある。Node 版は UTF-16 の 1 単位
    // (サロゲートの片方) だけを 見るので文字と判定しない。その結果に合わせて「当たり」にする。
    EXPECT_EQ(lines_of(findings), (std::vector<std::size_t>{1, 2, 7, 10, 11, 12, 13, 14}));
}

TEST(ScannerBoundary, MatchingIsCaseInsensitiveForNonAsciiValues) {
    const std::vector<Keyword> keywords = {keyword("k1", "ÉCOLE"), keyword("k2", "ΟΔΟΣ"),
                                           keyword("k3", "秘密案件")};
    const std::vector<Finding> findings =
        scan_text(keywords, "école\nécole ÉCOLE\nοδος\nΟΔΟΣ\n秘密案件の資料\nplain\n");
    EXPECT_EQ(lines_of(findings), (std::vector<std::size_t>{1, 2, 3, 4, 5}));
    EXPECT_EQ(findings[2].keyword_ids, (std::vector<std::string>{"k2"}));
}

TEST(ScannerBoundary, ReportsLineNumbersAcrossLineEndings) {
    const std::vector<Keyword> keywords = {keyword("k", "needle")};
    const std::vector<Finding> findings =
        scan_text(keywords, "x\r\nneedle\r\n\r\nneedle\nx\rneedle");
    // 単独の CR は行を分けない (5 行目は "x\rneedle")。
    EXPECT_EQ(lines_of(findings), (std::vector<std::size_t>{2, 4, 5}));
    EXPECT_TRUE(scan_text(keywords, "").empty());
    EXPECT_TRUE(scan_text(keywords, "no hit").empty());
}

TEST(ScannerBoundary, ListsEveryKeywordAndDetectorOnALine) {
    Keyword site = keyword("site-1", "zz-site");
    site.category = FindingKind::SiteName;
    const std::vector<Keyword> keywords = {keyword("b-second", "beta"), keyword("a-first", "alpha"),
                                           site};
    const std::string address = join({"10", "1", "2", "3"}, ".");
    const std::vector<Finding> findings =
        scan_text(keywords, "alpha beta zz-site " + address + "\nalpha\n",
                  TextScannerConfig{.detectors = enabled_builtin_detectors()});
    ASSERT_EQ(findings.size(), 2U);
    // 語は登録の順、その後ろに検出器。kinds は重複を除いて同じ順。
    EXPECT_EQ(
        to_text(to_json(findings[0])),
        R"({"file":"a.txt","line":1,"keywordIds":["b-second","a-first","site-1","private-ip"],)"
        R"("kinds":["keyword","site-name","private-ip"]})");
    EXPECT_EQ(to_text(to_json(findings[1])),
              R"({"file":"a.txt","line":2,"keywordIds":["a-first"]})");
}

// include_content は利用者が明示的に求めたときだけ。前後の空白を落とし、UTF-16 で 200
// 単位までに切る。
TEST(ScannerBoundary, ContentIsOptInTrimmedAndCut) {
    const std::vector<Keyword> keywords = {keyword("k", "needle")};
    EXPECT_FALSE(scan_text(keywords, "  needle  ")[0].content.has_value());

    const std::string long_line = "  needle " + std::string(300, 'x') + "  ";
    const std::vector<Finding> findings =
        scan_text(keywords, long_line, TextScannerConfig{.include_content = true});
    ASSERT_EQ(findings.size(), 1U);
    ASSERT_TRUE(findings[0].content.has_value());
    EXPECT_EQ(*findings[0].content, "needle " + std::string(193, 'x'));
    EXPECT_EQ(to_text(to_json(findings[0])),
              R"({"file":"a.txt","line":1,"keywordIds":["k"],"content":"needle )" +
                  std::string(193, 'x') + "\"}");

    // 199 単位の後ろに BMP の外の文字 (2 単位) が来たら、その文字の手前で切る。
    const std::string astral_line = "needle " + std::string(192, 'x') + "\xF0\x9F\x98\x80" + "tail";
    const std::vector<Finding> astral =
        scan_text(keywords, astral_line, TextScannerConfig{.include_content = true});
    EXPECT_EQ(*astral[0].content, "needle " + std::string(192, 'x'));
}

// 所見の file は、区切りを `/` にそろえ、登録語の値を伏せる。
TEST(ScannerBoundary, FindingPathIsNormalizedAndRedacted) {
    const std::vector<Keyword> keywords = {keyword("engagement-1", "HiddenProject")};
    const std::vector<Finding> findings = scan_text(
        keywords, "hiddenproject", {}, std::string("docs\\HIDDENPROJECT\\hiddenproject-notes.md"));
    ASSERT_EQ(findings.size(), 1U);
    EXPECT_EQ(findings[0].file, "docs/[engagement-1]/[engagement-1]-notes.md");
}

// 登録語の値は、所見・JSON・失敗の文言のどこにも出ない。
TEST(ScannerBoundary, KeywordValuesNeverAppearInFindingsOrFailures) {
    const TempDirectory root;
    root.make_directory("TopSecretName-docs");
    root.write_file("TopSecretName-docs/TopSecretName.md",
                    "about topsecretname\nTOPSECRETNAME again\n");
    const std::vector<Keyword> keywords = {keyword("codename-1", "TopSecretName")};
    const auto findings = scan_directory(root.utf8(), keywords);
    ASSERT_TRUE(findings.has_value());
    ASSERT_EQ(findings->size(), 2U);
    const std::string serialized = ascii_lower(to_text(to_json(*findings)));
    EXPECT_FALSE(contains(serialized, "topsecretname"));
    EXPECT_TRUE(contains(serialized, "[codename-1]-docs/[codename-1].md"));

    const auto invalid = scan_directory(
        root.utf8(), std::vector<Keyword>{keyword("leaks-TopSecretName", "TopSecretName")});
    ASSERT_FALSE(invalid.has_value());
    EXPECT_FALSE(contains(ascii_lower(invalid.error().message), "topsecretname"));
}

TEST(ScannerBoundary, ReturnsNothingWithoutKeywordsOrDetectors) {
    const TempDirectory root;
    root.write_file("a.md", "anything");
    EXPECT_EQ(scan_to_text(root, {}), "[]");
    // 語が無くても、検出器があれば走査する。
    root.write_file("b.md", "host " + join({"10", "1", "2", "3"}, ".") + "\n");
    EXPECT_EQ(scan_to_text(root, {}, ScanDirectoryConfig{.detectors = enabled_builtin_detectors()}),
              R"([{"file":"b.md","line":1,"keywordIds":["private-ip"],"kinds":["private-ip"]}])");
}

// ファイルの読み方: 不正な UTF-8 は U+FFFD に置き換えて読む。NUL を含むファイルは飛ばす。
TEST(ScannerBoundary, ReadsFilesLikeTheNodeImplementation) {
    const TempDirectory root;
    root.write_file("invalid-utf8.txt", "x\xFF HiddenProject \xC3\n");
    root.write_file("with-nul.txt", std::string("HiddenProject\0", 14));
    root.write_file("bom.txt", "\xEF\xBB\xBFHiddenProject\n");
    root.write_file("empty.txt", "");
    EXPECT_EQ(
        scan_to_text(root, {keyword("k", "hiddenproject")}),
        R"([{"file":"bom.txt","line":1,"keywordIds":["k"]},{"file":"invalid-utf8.txt","line":1,"keywordIds":["k"]}])");
}

TEST(ScannerBoundary, WalksDirectoriesInNameOrderAndSkipsIgnoredEntries) {
    const TempDirectory root;
    for (const std::string_view directory :
         {"b", "a", "a/deep", "node_modules", "build", "a/dist", "Temp", "logs"}) {
        root.make_directory(directory);
    }
    for (const std::string_view file : {"z.md",
                                        "b/one.md",
                                        "a/two.md",
                                        "a/deep/three.md",
                                        "node_modules/skip.md",
                                        "build/skip.md",
                                        "a/dist/skip.md",
                                        "Temp/skip.md",
                                        "logs/kept.md",
                                        ".env",
                                        ".env.local",
                                        "skip.png",
                                        "skip.PNG",
                                        "skip.min.js",
                                        "x.db-wal",
                                        "Cargo.lock",
                                        "package-lock.json",
                                        "yarn.lock",
                                        "notes.lock.txt",
                                        ".gitignore",
                                        "Makefile"}) {
        root.write_file(file, "needle");
    }
    const auto findings = scan_directory(root.utf8(), std::vector<Keyword>{keyword("k", "needle")});
    ASSERT_TRUE(findings.has_value());
    std::vector<std::string> files;
    for (const Finding& finding : *findings) files.push_back(finding.file);
    // "logs" は無視するディレクトリ "Logs" と大文字小文字が違うので走査する。".gitignore"
    // は拡張子なしの扱い。
    EXPECT_EQ(files,
              (std::vector<std::string>{".gitignore", "Makefile", "a/deep/three.md", "a/two.md",
                                        "b/one.md", "logs/kept.md", "notes.lock.txt", "z.md"}));
}

TEST(ScannerBoundary, DoesNotFollowSymbolicLinks) {
    const TempDirectory root;
    const TempDirectory outside;
    outside.write_file("secret.md", "needle");
    root.write_file("real.md", "needle");
    std::error_code error;
    std::filesystem::create_symlink(outside.path() / "secret.md", root.path() / "link.md", error);
    if (error) GTEST_SKIP() << "symbolic links are not available here";
    std::filesystem::create_directory_symlink(outside.path(), root.path() / "linked-directory",
                                              error);
    ASSERT_FALSE(error);
    EXPECT_EQ(scan_to_text(root, {keyword("k", "needle")}),
              R"([{"file":"real.md","line":1,"keywordIds":["k"]}])");
    // 追跡ファイルの一覧に入っていても、リンクは読まない。
    EXPECT_EQ(scan_to_text(root, {keyword("k", "needle")},
                           ScanDirectoryConfig{.relative_files =
                                                   std::vector<std::string>{"link.md", "real.md"}}),
              R"([{"file":"real.md","line":1,"keywordIds":["k"]}])");
}

TEST(ScannerBoundary, StrictModeReportsAnUnreadableRoot) {
    const TempDirectory root;
    const std::string missing = root.utf8() + "/missing-directory";
    const std::vector<Keyword> keywords = {keyword("k", "needle")};
    const auto lenient = scan_directory(missing, keywords);
    ASSERT_TRUE(lenient.has_value());
    EXPECT_TRUE(lenient->empty());
    const auto strict = scan_directory(missing, keywords, ScanDirectoryConfig{.strict = true});
    ASSERT_FALSE(strict.has_value());
    EXPECT_EQ(strict.error().code, LeakError::ScanFailed);
    EXPECT_FALSE(contains(strict.error().message, "missing-directory"))
        << "失敗の文言にパスを出さない";
}

TEST(ScannerBoundary, TrackedFileModeAppliesTheSameFilters) {
    const TempDirectory root;
    root.make_directory("docs");
    root.make_directory("node_modules/pkg");
    for (const std::string_view file :
         {"docs/a.md", "docs/b.md", "node_modules/pkg/c.md", "d.png", ".env"}) {
        root.write_file(file, "needle");
    }
    const std::string backslash_path = std::string("docs") + '\\' + "a.md";
    EXPECT_EQ(scan_to_text(root, {keyword("k", "needle")},
                           ScanDirectoryConfig{.ignore_patterns = {"docs/b.*"},
                                               .relative_files =
                                                   std::vector<std::string>{
                                                       backslash_path, "docs/b.md",
                                                       "node_modules/pkg/c.md", "d.png", ".env"}}),
              R"([{"file":"docs/a.md","line":1,"keywordIds":["k"]}])");
}

// ignore パターン (glob)。元の式の `^...$` と i フラグに合わせる。
TEST(PathFilter, MatchesGlobPatterns) {
    const auto ignores = [](std::string_view pattern, std::string_view path) {
        const std::vector<std::string> patterns = {std::string(pattern)};
        return PathFilter::create(patterns).matches_ignore_pattern(path);
    };
    EXPECT_TRUE(ignores("docs/allowed.md", "docs/allowed.md"));
    EXPECT_TRUE(ignores("docs/allowed.md", "DOCS/Allowed.MD")) << "大文字小文字を区別しない";
    EXPECT_FALSE(ignores("docs/allowed.md", "docs/allowed.md.bak")) << "全体が一致すること";
    EXPECT_FALSE(ignores("docs/allowed.md", "x/docs/allowed.md"));
    EXPECT_FALSE(ignores("docs/allowed.md", "docs/allowedxmd")) << "`.` は文字どおり";
    EXPECT_TRUE(ignores("*.md", "a.md"));
    EXPECT_FALSE(ignores("*.md", "docs/a.md")) << "`*` は区切りをまたがない";
    EXPECT_TRUE(ignores("**/*.md", "docs/deep/a.md"));
    EXPECT_FALSE(ignores("**/*.md", "a.md")) << "`**/` は区切りを 1 つ以上含む";
    EXPECT_TRUE(ignores("docs/**", "docs/a/b/c.txt"));
    EXPECT_TRUE(ignores("docs/**", "docs/"));
    EXPECT_FALSE(ignores("docs/**", "docs"));
    EXPECT_TRUE(ignores("a?c", "abc"));
    EXPECT_FALSE(ignores("a?c", "a/c")) << "`?` は区切りに一致しない";
    EXPECT_FALSE(ignores("a?c", "ac"));
    EXPECT_TRUE(ignores("./docs/a.md", "docs/a.md")) << "先頭の `./` を落とす";
    EXPECT_TRUE(ignores("/docs/a.md", "docs/a.md")) << "先頭の `/` を落とす";
    EXPECT_TRUE(ignores(std::string("docs") + '\\' + "a.md", "docs/a.md")) << "`\\` は `/` と同じ";
    EXPECT_TRUE(ignores("a+b(c)[d]{e}^$|.md", "a+b(c)[d]{e}^$|.md"))
        << "正規表現の記号は文字どおり";
    EXPECT_TRUE(ignores("資料/*.md", "資料/設計.md"));
    EXPECT_TRUE(ignores("ÉCOLE/*", "école/x")) << "非 ASCII も大文字小文字を区別しない";
    EXPECT_TRUE(ignores("a?b", "a日b"));
    EXPECT_FALSE(ignores("a?b",
                         "a\xF0\x9F\x98\x80"
                         "b"))
        << "BMP の外の文字は UTF-16 で 2 単位 (Node 版と同じ)";
    EXPECT_TRUE(ignores("a??b",
                        "a\xF0\x9F\x98\x80"
                        "b"));
    EXPECT_TRUE(ignores("*a*a*a*a*a*a*a*a*b", std::string(60, 'a') + "b"));
    EXPECT_FALSE(ignores("*a*a*a*a*a*a*a*a*b", std::string(60, 'a')))
        << "後戻りで時間が爆発しないこと";
    EXPECT_FALSE(ignores("", "a"));
    EXPECT_TRUE(ignores("", ""));
    EXPECT_FALSE(PathFilter::create().matches_ignore_pattern("a"));
}

TEST(PathFilter, IgnoresBuiltInDirectoriesNamesAndExtensions) {
    const PathFilter filter = PathFilter::create();
    for (const std::string_view path : {"node_modules/a.js",
                                        "src/node_modules/a.js",
                                        ".git/config",
                                        "a/build/b.txt",
                                        "Library/x",
                                        ".env",
                                        ".env.production",
                                        "src/.envrc",
                                        "Cargo.lock",
                                        "a/package-lock.json",
                                        "pnpm-lock.yaml",
                                        "env-leak-keywords.json",
                                        "a.min.js",
                                        "a.min.css",
                                        "x.db-shm",
                                        "x.db-wal",
                                        "photo.JPG",
                                        "a/b.Png",
                                        "x.lock",
                                        "lib.so",
                                        "a.woff2",
                                        "src\\node_modules\\a.js"}) {
        EXPECT_TRUE(filter.should_ignore(path)) << path;
    }
    for (const std::string_view path :
         {"src/main.cpp", "README.md", "build", "docs/build.md", "library/x", "node_modules",
          "a.lock.md", "env", "a.env", "x.minjs", ".gitignore", ".png", "Makefile", "a/b/c.txt",
          "lock", "x.so.1"}) {
        EXPECT_FALSE(filter.should_ignore(path)) << path;
    }
}

} // namespace
