#include "aiformat/common/atomic_write_file.h"
#include "aiformat/common/file_io.h"
#include "aiformat/common/path_utf8.h"
#include "aiformat/testing/temp_directory.h"
#include "aiformat/utf8bom/utf8bom.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

// aiformat-utf8bom の本体 (apps/utf8bom/utf8bom.cpp) のテスト。
// 移行元の scripts/utf8bom.mjs には自動テストが無いので、Node 版の挙動を読んで書いた。
// 期待値のうち Node で確かめたもの (拡張子の表など) は、その旨を書いてある。

namespace {

using aiformat::common::CommonError;
using aiformat::common::CommonExpected;
using aiformat::testing::TempDirectory;
using aiformat::utf8bom::Console;
using aiformat::utf8bom::FileAccess;
using aiformat::utf8bom::Options;
using namespace std::string_literals;

const std::string bom_bytes = "\xEF\xBB\xBF";
const std::string check_mark = "\xE2\x9C\x93"; // ✓
const std::string cross_mark = "\xE2\x9C\x97"; // ✗

[[nodiscard]] Options parse(const std::vector<std::string>& arguments) {
    const CommonExpected<Options> options = aiformat::utf8bom::parse_options(arguments);
    EXPECT_TRUE(options.has_value());
    return options ? *options : Options{};
}

// 実行の結果 (終了コードと、標準出力・標準エラーに書かれた文字列)。
struct Outcome {
    int exit_code = -1;
    std::string out{};
    std::string err{};
};

[[nodiscard]] Outcome run(const std::vector<std::string>& arguments, const FileAccess& files) {
    Outcome outcome;
    const Console console{.out = [&outcome](std::string_view text) { outcome.out.append(text); },
                          .err = [&outcome](std::string_view text) { outcome.err.append(text); }};
    const CommonExpected<int> exit_code = aiformat::utf8bom::run(arguments, console, files);
    EXPECT_TRUE(exit_code.has_value());
    if (exit_code) outcome.exit_code = *exit_code;
    return outcome;
}

[[nodiscard]] Outcome run(const std::vector<std::string>& arguments) {
    return run(arguments, aiformat::utf8bom::default_file_access());
}

[[nodiscard]] std::string read(const TempDirectory& directory, std::string_view relative) {
    const CommonExpected<std::string> bytes =
        aiformat::common::read_file(directory.path() / aiformat::common::path_from_utf8(relative));
    EXPECT_TRUE(bytes.has_value()) << "cannot read " << relative;
    return bytes ? *bytes : std::string();
}

// ツリーの中の全ファイル (シンボリックリンクは辿らない) の、相対パス → 中身と更新時刻。
struct FileState {
    std::string bytes{};
    std::filesystem::file_time_type modified{};

    [[nodiscard]] bool operator==(const FileState& other) const = default;
};

[[nodiscard]] std::map<std::string, FileState> snapshot(const TempDirectory& directory) {
    std::map<std::string, FileState> files;
    std::error_code error;
    std::filesystem::recursive_directory_iterator iterator(directory.path(), error);
    const std::filesystem::recursive_directory_iterator end;
    while (!error && iterator != end) {
        if (iterator->is_regular_file() && !iterator->is_symlink()) {
            const std::string relative = aiformat::common::path_to_generic_utf8(
                iterator->path().lexically_relative(directory.path()));
            const CommonExpected<std::string> bytes = aiformat::common::read_file(iterator->path());
            EXPECT_TRUE(bytes.has_value());
            files[relative] = FileState{.bytes = bytes ? *bytes : std::string(),
                                        .modified = iterator->last_write_time()};
        }
        iterator.increment(error);
    }
    EXPECT_FALSE(error);
    return files;
}

// native な区切りでつないだ相対パス (出力に現れる形)。
[[nodiscard]] std::string native(std::string_view generic) {
    return aiformat::common::path_to_utf8(
        aiformat::common::path_from_utf8(generic).make_preferred());
}

// ---------------------------------------------------------------- 引数

TEST(Utf8BomOptions, DirectoryOnlyUsesTheDefaults) {
    const Options options = parse({"src"});
    EXPECT_EQ(options.directory, "src");
    EXPECT_FALSE(options.dry_run);
    EXPECT_FALSE(options.force);
    const std::vector<std::string> expected = {".c",   ".cpp", ".h",  ".hpp", ".cc",  ".cxx",
                                               ".hxx", ".cs",  ".ts", ".tsx", ".js",  ".jsx",
                                               ".mjs", ".mts", ".rs", ".py",  ".java"};
    EXPECT_EQ(options.extensions, expected);
    EXPECT_EQ(aiformat::utf8bom::default_extensions(), expected);
}

TEST(Utf8BomOptions, FlagsCanComeBeforeOrAfterTheDirectory) {
    const Options before = parse({"--dry-run", "--force", "src"});
    EXPECT_EQ(before.directory, "src");
    EXPECT_TRUE(before.dry_run);
    EXPECT_TRUE(before.force);

    const Options after = parse({"src", "--force"});
    EXPECT_EQ(after.directory, "src");
    EXPECT_FALSE(after.dry_run);
    EXPECT_TRUE(after.force);
}

TEST(Utf8BomOptions, ExtAddsTheLeadingDotAndKeepsTheCase) {
    const std::vector<std::string> expected = {".cpp", ".h", ".PY"};
    EXPECT_EQ(parse({"src", "--ext", "cpp,.h,PY"}).extensions, expected);
}

TEST(Utf8BomOptions, ExtDropsDuplicatesAndKeepsTheFirstPosition) {
    const std::vector<std::string> expected = {".c", ".h"};
    EXPECT_EQ(parse({"src", "--ext", ".c,.h,c,.c"}).extensions, expected);
}

// Node 版の `"c,,h,".split(",")` は空の要素を残し、それが `.` になる。
TEST(Utf8BomOptions, ExtTurnsEmptyElementsIntoASingleDot) {
    const std::vector<std::string> with_gaps = {".c", ".", ".h"};
    EXPECT_EQ(parse({"src", "--ext", "c,,h,"}).extensions, with_gaps);
    const std::vector<std::string> only_dot = {"."};
    EXPECT_EQ(parse({"src", "--ext", ""}).extensions, only_dot);
}

TEST(Utf8BomOptions, TheLastExtWins) {
    const std::vector<std::string> expected = {".py"};
    EXPECT_EQ(parse({"src", "--ext", ".c", "--ext", ".py"}).extensions, expected);
}

// 値の無い `--ext` は `--` で始まる知らない引数と同じく無視する。
TEST(Utf8BomOptions, ExtWithoutAValueIsIgnored) {
    const Options options = parse({"src", "--ext"});
    EXPECT_EQ(options.directory, "src");
    EXPECT_EQ(options.extensions, aiformat::utf8bom::default_extensions());
}

// `--ext` は次の引数が何であっても値として読む。
TEST(Utf8BomOptions, ExtTakesTheNextArgumentEvenIfItLooksLikeAFlag) {
    const Options options = parse({"src", "--ext", "--dry-run"});
    EXPECT_FALSE(options.dry_run);
    const std::vector<std::string> expected = {".--dry-run"};
    EXPECT_EQ(options.extensions, expected);
}

TEST(Utf8BomOptions, UnknownDoubleDashArgumentsAreIgnored) {
    const Options options = parse({"--unknown", "src", "--verbose=1"});
    EXPECT_EQ(options.directory, "src");
    EXPECT_FALSE(options.dry_run);
    EXPECT_FALSE(options.force);
}

TEST(Utf8BomOptions, TheLastDirectoryWins) {
    EXPECT_EQ(parse({"first", "second"}).directory, "second");
}

// `--` で始まらない引数はディレクトリとして読む (`-x` もそう)。
TEST(Utf8BomOptions, ASingleDashArgumentIsADirectory) { EXPECT_EQ(parse({"-x"}).directory, "-x"); }

TEST(Utf8BomOptions, FailsWithoutADirectory) {
    for (const std::vector<std::string>& arguments :
         {std::vector<std::string>{}, std::vector<std::string>{"--dry-run", "--force"},
          std::vector<std::string>{""}, std::vector<std::string>{"--ext", "src"},
          std::vector<std::string>{"src", ""}}) {
        const CommonExpected<Options> options = aiformat::utf8bom::parse_options(arguments);
        ASSERT_FALSE(options.has_value());
        EXPECT_EQ(options.error().code, CommonError::InvalidArgument);
    }
}

// ---------------------------------------------------------------- 拡張子と BOM

// 期待値は Node 22 の `path.extname(name).toLowerCase()` の結果。
TEST(Utf8BomExtension, MatchesNodeExtnameLowercased) {
    const std::vector<std::pair<std::string, std::string>> cases = {
        {"a.c", ".c"},
        {"A.CPP", ".cpp"},
        {"a.Cpp", ".cpp"},
        {"a.b.c", ".c"},
        {"archive.tar.GZ", ".gz"},
        {"a..c", ".c"},
        {"..a", ".a"},
        {"...a", ".a"},
        {".a.b", ".b"},
        {"a.b c", ".b c"},
        {"x.\xC3\x89", ".\xC3\xA9"},                    // É → é
        {"x.\xCE\x91\xCE\xA3", ".\xCE\xB1\xCF\x82"},    // ΑΣ → ας (語末のシグマ)
        {"x.\xC4\xB0", ".i\xCC\x87"},                   // İ → i + U+0307
        {"\xEF\xBD\x81.\xEF\xBC\xA3", ".\xEF\xBD\x83"}, // 全角の ａ.Ｃ → .ｃ
    };
    for (const auto& [name, expected] : cases)
        EXPECT_EQ(aiformat::utf8bom::lowercase_extension(name), expected) << name;
}

TEST(Utf8BomExtension, IsEmptyWithoutAnExtension) {
    for (const std::string_view name : {"", "noext", ".", "..", ".bashrc", ".c", ". "})
        EXPECT_EQ(aiformat::utf8bom::lowercase_extension(name), "") << name;
}

TEST(Utf8BomExtension, IsASingleDotWhenTheNameEndsWithADot) {
    for (const std::string_view name : {"a.", "a.b.", "..."})
        EXPECT_EQ(aiformat::utf8bom::lowercase_extension(name), ".") << name;
}

TEST(Utf8BomBytes, HasBomNeedsAllThreeBytesAtTheStart) {
    using aiformat::utf8bom::has_bom;
    EXPECT_FALSE(has_bom(""));
    EXPECT_FALSE(has_bom("\xEF"));
    EXPECT_FALSE(has_bom("\xEF\xBB"));
    EXPECT_TRUE(has_bom("\xEF\xBB\xBF"));
    EXPECT_TRUE(has_bom("\xEF\xBB\xBFtext"));
    EXPECT_FALSE(has_bom("\xEF\xBB\xBEtext"));
    EXPECT_FALSE(has_bom("text\xEF\xBB\xBF"));
    EXPECT_FALSE(has_bom(std::string_view("\0\xEF\xBB\xBF", 4)));
    EXPECT_FALSE(has_bom("\xFF\xFE")); // UTF-16 の BOM は UTF-8 の BOM ではない
}

TEST(Utf8BomBytes, WithBomPrependsOrReplacesExactlyOneBom) {
    using aiformat::utf8bom::with_bom;
    EXPECT_EQ(with_bom(""), bom_bytes);
    EXPECT_EQ(with_bom("abc"), bom_bytes + "abc");
    EXPECT_EQ(with_bom(bom_bytes), bom_bytes);
    EXPECT_EQ(with_bom(bom_bytes + "abc"), bom_bytes + "abc");
    // 2 つ重なった BOM は 1 つだけ外して付け直すので、変わらない (Node 版と同じ)。
    EXPECT_EQ(with_bom(bom_bytes + bom_bytes + "abc"), bom_bytes + bom_bytes + "abc");
    // BOM の先頭 2 バイトだけのファイルは BOM 無しとして扱う。
    EXPECT_EQ(with_bom("\xEF\xBB"), bom_bytes + "\xEF\xBB");
    // NUL や UTF-8 でないバイトもそのまま残す。
    const std::string binary = "\0\x01\xFF\xFE\r\n"s;
    EXPECT_EQ(with_bom(binary), bom_bytes + binary);
}

// ---------------------------------------------------------------- 実行

TEST(Utf8BomRun, AddsTheBomToTargetFilesAndReportsThem) {
    const TempDirectory directory;
    directory.make_directory("sub/deep");
    directory.write_file("a.cpp", "int main() {}\n");
    directory.write_file("sub/x.py", "print(1)\n");
    directory.write_file("sub/deep/y.ts", "let y;\n");

    const Outcome outcome = run({directory.utf8()});
    EXPECT_EQ(outcome.exit_code, 0);
    EXPECT_EQ(outcome.err, "");
    EXPECT_EQ(outcome.out, "utf8bom: scanning " + directory.utf8() +
                               "\n"
                               "  Extensions: .c, .cpp, .h, .hpp, .cc, .cxx, .hxx, .cs, .ts, "
                               ".tsx, .js, .jsx, .mjs, .mts, .rs, .py, .java\n"
                               "\n"
                               "  " +
                               check_mark +
                               " a.cpp\n"
                               "  " +
                               check_mark + " " + native("sub/deep/y.ts") +
                               "\n"
                               "  " +
                               check_mark + " " + native("sub/x.py") +
                               "\n"
                               "\n"
                               "--- Summary ---\n"
                               "  Scanned:   3\n"
                               "  Converted: 3\n"
                               "  Skipped:   0 (already BOM)\n");
    EXPECT_EQ(read(directory, "a.cpp"), bom_bytes + "int main() {}\n");
    EXPECT_EQ(read(directory, "sub/x.py"), bom_bytes + "print(1)\n");
    EXPECT_EQ(read(directory, "sub/deep/y.ts"), bom_bytes + "let y;\n");
}

TEST(Utf8BomRun, KeepsBinaryContentBytesExactly) {
    const TempDirectory directory;
    const std::string binary = "\0\x01\xFF\xFE line\r\nnext\r\n"s;
    directory.write_file("data.c", binary);
    directory.write_file("empty.c", "");
    directory.write_file("two.c", "\xEF\xBB");

    EXPECT_EQ(run({directory.utf8()}).exit_code, 0);
    EXPECT_EQ(read(directory, "data.c"), bom_bytes + binary);
    EXPECT_EQ(read(directory, "empty.c"), bom_bytes);
    EXPECT_EQ(read(directory, "two.c"), bom_bytes + "\xEF\xBB");
}

// 対象外のファイルと、辿らないディレクトリの中には触れない (中身も更新時刻も変わらない)。
TEST(Utf8BomRun, DoesNotTouchFilesOutsideTheTargets) {
    const TempDirectory directory;
    for (const std::string_view skipped :
         {".git", ".hidden", "node_modules", "build", "dist", "out", "target", "__pycache__"}) {
        directory.make_directory(skipped);
        directory.write_file(std::string(skipped) + "/inside.c", "skipped directory\n");
    }
    directory.make_directory("sub");
    directory.write_file("notes.txt", "not a target extension\n");
    directory.write_file("noext", "no extension\n");
    directory.write_file("shader.glsl", "void main() {}\n");
    directory.write_file(".c", "the name is only an extension\n");
    directory.write_file("sub/readme.md", "# readme\n");
    directory.write_file("already.h", bom_bytes + "#pragma once\n");
    directory.write_file("target.c", "int x;\n");
    const std::map<std::string, FileState> before = snapshot(directory);

    const Outcome outcome = run({directory.utf8()});
    EXPECT_EQ(outcome.exit_code, 0);
    EXPECT_EQ(outcome.err, "");

    std::map<std::string, FileState> expected = before;
    expected.erase("target.c");
    std::map<std::string, FileState> after = snapshot(directory);
    EXPECT_EQ(after.at("target.c").bytes, bom_bytes + "int x;\n");
    after.erase("target.c");
    // 一時ファイルなどの余計なファイルも残っていない。
    EXPECT_EQ(after, expected);
    EXPECT_NE(outcome.out.find("  Scanned:   2\n"), std::string::npos);
    EXPECT_NE(outcome.out.find("  Converted: 1\n"), std::string::npos);
    EXPECT_NE(outcome.out.find("  Skipped:   1 (already BOM)\n"), std::string::npos);
}

// 名前が辿らないディレクトリと大文字小文字だけ違うものは辿る (Node 版は完全一致で比べる)。
TEST(Utf8BomRun, SkippedDirectoryNamesAreCaseSensitive) {
    const TempDirectory directory;
    directory.make_directory("Build");
    directory.make_directory("buildx");
    directory.write_file("Build/a.c", "a\n");
    directory.write_file("buildx/b.c", "b\n");

    EXPECT_EQ(run({directory.utf8()}).exit_code, 0);
    EXPECT_EQ(read(directory, "Build/a.c"), bom_bytes + "a\n");
    EXPECT_EQ(read(directory, "buildx/b.c"), bom_bytes + "b\n");
}

// 起点に指定したディレクトリ自体の名前は見ない (`build` を直接指定すれば中を変換する)。
TEST(Utf8BomRun, TheStartDirectoryItselfIsNeverSkipped) {
    const TempDirectory directory;
    directory.make_directory("build");
    directory.write_file("build/a.c", "a\n");

    const std::string start = directory.utf8() + "/build";
    EXPECT_EQ(run({start}).exit_code, 0);
    EXPECT_EQ(read(directory, "build/a.c"), bom_bytes + "a\n");
}

TEST(Utf8BomRun, MatchesExtensionsCaseInsensitivelyOnTheFileSide) {
    const TempDirectory directory;
    directory.write_file("UPPER.CPP", "upper\n");
    directory.write_file("Mixed.Hpp", "mixed\n");
    directory.write_file(".hidden.c", "hidden file\n");

    EXPECT_EQ(run({directory.utf8()}).exit_code, 0);
    EXPECT_EQ(read(directory, "UPPER.CPP"), bom_bytes + "upper\n");
    EXPECT_EQ(read(directory, "Mixed.Hpp"), bom_bytes + "mixed\n");
    EXPECT_EQ(read(directory, ".hidden.c"), bom_bytes + "hidden file\n");
}

// `--ext` の側は小文字にしないので、大文字で指定した拡張子はどのファイルにも一致しない
// (Node 版と同じ)。
TEST(Utf8BomRun, AnUppercaseExtOptionMatchesNothing) {
    const TempDirectory directory;
    directory.write_file("UPPER.CPP", "upper\n");
    directory.write_file("lower.cpp", "lower\n");

    const Outcome outcome = run({directory.utf8(), "--ext", ".CPP"});
    EXPECT_EQ(outcome.exit_code, 0);
    EXPECT_NE(outcome.out.find("  Extensions: .CPP\n"), std::string::npos);
    EXPECT_NE(outcome.out.find("  Scanned:   0\n"), std::string::npos);
    EXPECT_EQ(read(directory, "UPPER.CPP"), "upper\n");
    EXPECT_EQ(read(directory, "lower.cpp"), "lower\n");
}

TEST(Utf8BomRun, ExtLimitsTheTargets) {
    const TempDirectory directory;
    directory.write_file("a.cpp", "cpp\n");
    directory.write_file("b.py", "py\n");
    directory.write_file("c.txt", "txt\n");

    const Outcome outcome = run({directory.utf8(), "--ext", "txt,.py"});
    EXPECT_EQ(outcome.exit_code, 0);
    EXPECT_NE(outcome.out.find("  Extensions: .txt, .py\n"), std::string::npos);
    EXPECT_EQ(read(directory, "a.cpp"), "cpp\n");
    EXPECT_EQ(read(directory, "b.py"), bom_bytes + "py\n");
    EXPECT_EQ(read(directory, "c.txt"), bom_bytes + "txt\n");
}

TEST(Utf8BomRun, SkipsFilesThatAlreadyHaveTheBom) {
    const TempDirectory directory;
    directory.write_file("already.c", bom_bytes + "x\n");
    directory.write_file("only-bom.c", bom_bytes);
    const std::map<std::string, FileState> before = snapshot(directory);

    const Outcome outcome = run({directory.utf8()});
    EXPECT_EQ(outcome.exit_code, 0);
    EXPECT_EQ(outcome.out, "utf8bom: scanning " + directory.utf8() +
                               "\n"
                               "  Extensions: .c, .cpp, .h, .hpp, .cc, .cxx, .hxx, .cs, .ts, "
                               ".tsx, .js, .jsx, .mjs, .mts, .rs, .py, .java\n"
                               "\n"
                               "\n"
                               "--- Summary ---\n"
                               "  Scanned:   2\n"
                               "  Converted: 0\n"
                               "  Skipped:   2 (already BOM)\n");
    EXPECT_EQ(snapshot(directory), before);
}

// --force は BOM 付きのファイルも書き直す。BOM は 1 つのままで、中身は変わらない。
TEST(Utf8BomRun, ForceRewritesFilesThatAlreadyHaveTheBom) {
    const TempDirectory directory;
    directory.write_file("already.c", bom_bytes + "x\n");
    directory.write_file("plain.c", "y\n");

    const Outcome outcome = run({directory.utf8(), "--force"});
    EXPECT_EQ(outcome.exit_code, 0);
    EXPECT_NE(outcome.out.find("  " + check_mark + " already.c\n"), std::string::npos);
    EXPECT_NE(outcome.out.find("  " + check_mark + " plain.c\n"), std::string::npos);
    EXPECT_NE(outcome.out.find("  Converted: 2\n"), std::string::npos);
    EXPECT_NE(outcome.out.find("  Skipped:   0 (already BOM)\n"), std::string::npos);
    EXPECT_EQ(read(directory, "already.c"), bom_bytes + "x\n");
    EXPECT_EQ(read(directory, "plain.c"), bom_bytes + "y\n");
}

TEST(Utf8BomRun, DryRunListsTheFilesWithoutChangingAnything) {
    const TempDirectory directory;
    directory.make_directory("sub");
    directory.write_file("already.c", bom_bytes + "x\n");
    directory.write_file("plain.c", "y\n");
    directory.write_file("sub/z.py", "z\n");
    const std::map<std::string, FileState> before = snapshot(directory);
    const std::string root = directory.utf8();
    const std::string separator = native("/");

    const Outcome outcome = run({root, "--dry-run"});
    EXPECT_EQ(outcome.exit_code, 0);
    EXPECT_EQ(outcome.err, "");
    EXPECT_EQ(outcome.out, "utf8bom: scanning " + root +
                               "\n"
                               "  Extensions: .c, .cpp, .h, .hpp, .cc, .cxx, .hxx, .cs, .ts, "
                               ".tsx, .js, .jsx, .mjs, .mts, .rs, .py, .java\n"
                               "  Mode: dry-run (no changes)\n"
                               "\n"
                               "  [convert] " +
                               root + separator +
                               "plain.c (needs BOM)\n"
                               "  [convert] " +
                               root + separator + native("sub/z.py") +
                               " (needs BOM)\n"
                               "\n"
                               "--- Summary ---\n"
                               "  Scanned:   3\n"
                               "  Converted: 2\n"
                               "  Skipped:   1 (already BOM)\n");
    EXPECT_EQ(snapshot(directory), before);
}

TEST(Utf8BomRun, DryRunWithForceAlsoListsFilesThatAlreadyHaveTheBom) {
    const TempDirectory directory;
    directory.write_file("already.c", bom_bytes + "x\n");
    const std::map<std::string, FileState> before = snapshot(directory);

    const Outcome outcome = run({directory.utf8(), "--dry-run", "--force"});
    EXPECT_EQ(outcome.exit_code, 0);
    EXPECT_NE(outcome.out.find("already.c (already BOM, --force)\n"), std::string::npos);
    EXPECT_NE(outcome.out.find("  Converted: 1\n"), std::string::npos);
    EXPECT_EQ(snapshot(directory), before);
}

TEST(Utf8BomRun, AnEmptyDirectoryReportsZeroFiles) {
    const TempDirectory directory;
    const Outcome outcome = run({directory.utf8(), "--ext", ".c"});
    EXPECT_EQ(outcome.exit_code, 0);
    EXPECT_EQ(outcome.err, "");
    EXPECT_EQ(outcome.out, "utf8bom: scanning " + directory.utf8() +
                               "\n"
                               "  Extensions: .c\n"
                               "\n"
                               "\n"
                               "--- Summary ---\n"
                               "  Scanned:   0\n"
                               "  Converted: 0\n"
                               "  Skipped:   0 (already BOM)\n");
}

// `.` と `..` と末尾の区切りは畳んでから表示する (Node 版の path.resolve と同じ)。
TEST(Utf8BomRun, NormalizesTheDirectoryBeforePrintingIt) {
    const TempDirectory directory;
    directory.make_directory("sub");
    directory.write_file("a.c", "a\n");

    const Outcome outcome = run({directory.utf8() + "/sub/.././/", "--dry-run"});
    EXPECT_EQ(outcome.exit_code, 0);
    EXPECT_TRUE(outcome.out.starts_with("utf8bom: scanning " + directory.utf8() + "\n"));
    EXPECT_NE(
        outcome.out.find("  [convert] " + directory.utf8() + native("/") + "a.c (needs BOM)\n"),
        std::string::npos);
}

TEST(Utf8BomRun, HandlesNonAsciiNames) {
    const TempDirectory directory;
    directory.make_directory("日本語 ディレクトリ");
    directory.write_file("日本語 ディレクトリ/名前.cpp", "// コメント\n");

    const Outcome outcome = run({directory.utf8()});
    EXPECT_EQ(outcome.exit_code, 0);
    EXPECT_NE(
        outcome.out.find("  " + check_mark + " " + native("日本語 ディレクトリ/名前.cpp") + "\n"),
        std::string::npos);
    EXPECT_EQ(read(directory, "日本語 ディレクトリ/名前.cpp"), bom_bytes + "// コメント\n");
}

// シンボリックリンクは、ファイルを指すものもディレクトリを指すものも辿らない
// (Node 版の Dirent.isFile / isDirectory はリンクに対して偽を返す)。
TEST(Utf8BomRun, DoesNotFollowSymbolicLinks) {
    const TempDirectory directory;
    const TempDirectory outside;
    outside.make_directory("dir");
    outside.write_file("target.c", "outside file\n");
    outside.write_file("dir/inside.c", "outside directory\n");
    std::error_code error;
    std::filesystem::create_symlink(outside.path() / "target.c", directory.path() / "link.c",
                                    error);
    if (error) GTEST_SKIP() << "cannot create a symbolic link on this platform";
    std::filesystem::create_directory_symlink(outside.path() / "dir", directory.path() / "linkdir",
                                              error);
    if (error) GTEST_SKIP() << "cannot create a symbolic link on this platform";

    const Outcome outcome = run({directory.utf8()});
    EXPECT_EQ(outcome.exit_code, 0);
    EXPECT_NE(outcome.out.find("  Scanned:   0\n"), std::string::npos);
    EXPECT_EQ(read(outside, "target.c"), "outside file\n");
    EXPECT_EQ(read(outside, "dir/inside.c"), "outside directory\n");
    EXPECT_TRUE(std::filesystem::is_symlink(directory.path() / "link.c"));
}

// atomic_write_file は新しいファイルに置き換えるが、許可ビットは元のままにする。
TEST(Utf8BomRun, KeepsTheFilePermissions) {
    const TempDirectory directory;
    directory.write_file("script.py", "#!/usr/bin/env python3\n");
    const std::filesystem::path script = directory.path() / "script.py";
    const std::filesystem::perms wanted = std::filesystem::perms::owner_all |
                                          std::filesystem::perms::group_read |
                                          std::filesystem::perms::group_exec;
    std::error_code error;
    std::filesystem::permissions(script, wanted, error);
    ASSERT_FALSE(error);
    if (std::filesystem::status(script).permissions() != wanted)
        GTEST_SKIP() << "this platform does not keep POSIX permission bits";

    EXPECT_EQ(run({directory.utf8()}).exit_code, 0);
    EXPECT_EQ(read(directory, "script.py"), bom_bytes + "#!/usr/bin/env python3\n");
    EXPECT_EQ(std::filesystem::status(script).permissions(), wanted);
}

// ---------------------------------------------------------------- 失敗

TEST(Utf8BomRun, PrintsTheUsageAndFailsWithoutADirectory) {
    for (const std::vector<std::string>& arguments :
         {std::vector<std::string>{}, std::vector<std::string>{"--dry-run"},
          std::vector<std::string>{""}}) {
        const Outcome outcome = run(arguments);
        EXPECT_EQ(outcome.exit_code, 1);
        EXPECT_EQ(outcome.out, "");
        EXPECT_EQ(outcome.err,
                  "Usage: aiformat-utf8bom <directory> [--dry-run] [--force] [--ext .cpp,.h]\n");
    }
}

TEST(Utf8BomRun, FailsWhenTheDirectoryDoesNotExist) {
    const TempDirectory directory;
    const std::string missing = directory.utf8() + native("/") + "missing";
    const Outcome outcome = run({missing});
    EXPECT_EQ(outcome.exit_code, 1);
    EXPECT_EQ(outcome.out, "");
    EXPECT_EQ(outcome.err, "Error: " + missing + " does not exist\n");
}

TEST(Utf8BomRun, FailsWhenTheDirectoryIsAFile) {
    const TempDirectory directory;
    directory.write_file("file.c", "x\n");
    const std::string file = directory.utf8() + native("/") + "file.c";
    const Outcome outcome = run({file});
    EXPECT_EQ(outcome.exit_code, 1);
    EXPECT_EQ(outcome.out, "");
    EXPECT_EQ(outcome.err, "Error: " + file + " is not a directory\n");
    EXPECT_EQ(read(directory, "file.c"), "x\n");
}

// 読めないファイルは Errors に数えて先へ進み、終了コードは 0 のまま (Node 版と同じ)。
TEST(Utf8BomRun, CountsAReadFailureAndContinues) {
    const TempDirectory directory;
    directory.write_file("a.c", "a\n");
    directory.write_file("b.c", "b\n");
    directory.write_file("c.c", "c\n");
    FileAccess files = aiformat::utf8bom::default_file_access();
    files.read = [](const std::filesystem::path& path) -> CommonExpected<std::string> {
        if (path.filename() == "b.c")
            return aiformat::common::make_failure(CommonError::FileReadFailed, "read failed");
        return aiformat::common::read_file(path);
    };
    const std::string failed = directory.utf8() + native("/") + "b.c";

    const Outcome outcome = run({directory.utf8()}, files);
    EXPECT_EQ(outcome.exit_code, 0);
    EXPECT_EQ(outcome.err, "  " + cross_mark + " " + failed + ": read failed\n");
    EXPECT_EQ(outcome.out, "utf8bom: scanning " + directory.utf8() +
                               "\n"
                               "  Extensions: .c, .cpp, .h, .hpp, .cc, .cxx, .hxx, .cs, .ts, "
                               ".tsx, .js, .jsx, .mjs, .mts, .rs, .py, .java\n"
                               "\n"
                               "  " +
                               check_mark +
                               " a.c\n"
                               "  " +
                               check_mark +
                               " c.c\n"
                               "\n"
                               "--- Summary ---\n"
                               "  Scanned:   3\n"
                               "  Converted: 2\n"
                               "  Skipped:   0 (already BOM)\n"
                               "  Errors:    1\n"
                               "    - " +
                               failed + "\n");
    EXPECT_EQ(read(directory, "a.c"), bom_bytes + "a\n");
    EXPECT_EQ(read(directory, "b.c"), "b\n");
    EXPECT_EQ(read(directory, "c.c"), bom_bytes + "c\n");
}

// 書けなかったファイルは元のまま残り、Errors に数える。
TEST(Utf8BomRun, CountsAWriteFailureAndLeavesTheFileUnchanged) {
    const TempDirectory directory;
    directory.write_file("a.c", "a\n");
    directory.write_file("b.c", "b\n");
    std::vector<std::string> written;
    FileAccess files = aiformat::utf8bom::default_file_access();
    files.write = [&written](const std::filesystem::path& path,
                             std::string_view bytes) -> CommonExpected<void> {
        written.emplace_back(bytes);
        if (path.filename() == "a.c")
            return aiformat::common::make_failure(CommonError::FileWriteFailed, "write failed");
        return aiformat::common::atomic_write_file(path, bytes);
    };
    const std::map<std::string, FileState> before = snapshot(directory);
    const std::string failed = directory.utf8() + native("/") + "a.c";

    const Outcome outcome = run({directory.utf8()}, files);
    EXPECT_EQ(outcome.exit_code, 0);
    EXPECT_EQ(outcome.err, "  " + cross_mark + " " + failed + ": write failed\n");
    EXPECT_NE(outcome.out.find("  Scanned:   2\n"
                               "  Converted: 1\n"
                               "  Skipped:   0 (already BOM)\n"
                               "  Errors:    1\n"
                               "    - " +
                               failed + "\n"),
              std::string::npos);
    EXPECT_EQ(outcome.out.find(check_mark + " a.c"), std::string::npos);
    const std::vector<std::string> expected_writes = {bom_bytes + "a\n", bom_bytes + "b\n"};
    EXPECT_EQ(written, expected_writes);
    EXPECT_EQ(snapshot(directory).at("a.c"), before.at("a.c"));
    EXPECT_EQ(read(directory, "b.c"), bom_bytes + "b\n");
}

// --dry-run では書き込みを 1 回も呼ばない。
TEST(Utf8BomRun, DryRunNeverCallsTheWriter) {
    const TempDirectory directory;
    directory.write_file("a.c", "a\n");
    directory.write_file("b.c", bom_bytes + "b\n");
    std::size_t writes = 0;
    FileAccess files = aiformat::utf8bom::default_file_access();
    files.write = [&writes](const std::filesystem::path&,
                            std::string_view) -> CommonExpected<void> {
        ++writes;
        return {};
    };

    EXPECT_EQ(run({directory.utf8(), "--dry-run", "--force"}, files).exit_code, 0);
    EXPECT_EQ(writes, 0U);
}

// 途中のディレクトリを読めなくなったら、集計を出さずに終了コード 1 で終わる
// (Node 版は readdir の例外で止まる)。それまでに変換したファイルは変換されたまま。
TEST(Utf8BomRun, StopsWhenASubdirectoryCannotBeRead) {
    const TempDirectory directory;
    directory.make_directory("zz-removed");
    directory.write_file("a.c", "a\n");
    directory.write_file("zz-removed/b.c", "b\n");
    const std::filesystem::path removed = directory.path() / "zz-removed";
    // a.c を読む時点では zz-removed は一覧に入っている。そこで消して、辿るときに失敗させる。
    FileAccess files = aiformat::utf8bom::default_file_access();
    files.read = [&removed](const std::filesystem::path& path) -> CommonExpected<std::string> {
        std::error_code error;
        std::filesystem::remove_all(removed, error);
        return aiformat::common::read_file(path);
    };

    const Outcome outcome = run({directory.utf8()}, files);
    EXPECT_EQ(outcome.exit_code, 1);
    EXPECT_EQ(outcome.err,
              "Error: cannot read directory " + directory.utf8() + native("/") + "zz-removed\n");
    EXPECT_EQ(outcome.out.find("--- Summary ---"), std::string::npos);
    EXPECT_NE(outcome.out.find("  " + check_mark + " a.c\n"), std::string::npos);
    EXPECT_EQ(read(directory, "a.c"), bom_bytes + "a\n");
}

} // namespace
