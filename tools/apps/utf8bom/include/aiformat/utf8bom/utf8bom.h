#pragma once

#include "aiformat/common/error.h"

#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// aiformat-utf8bom の本体。scripts/utf8bom.mjs の移植。
// ディレクトリを辿り、対象の拡張子のファイルの先頭に UTF-8 の BOM (EF BB BF) を付ける。

namespace aiformat::utf8bom {

// UTF-8 の BOM。
inline constexpr std::string_view kBom = "\xEF\xBB\xBF";

// 引数が足りないときに標準エラーへ出す 1 行 (改行なし)。
inline constexpr std::string_view kUsage =
    "Usage: aiformat-utf8bom <directory> [--dry-run] [--force] [--ext .cpp,.h]";

// コマンドラインの指定。
struct Options {
    std::string directory{}; // 指定されたまま (UTF-8)。絶対パスにするのは run の中
    bool dry_run = false;
    bool force = false;
    // 対象の拡張子 (`.` で始まる)。指定された順で、重複は除く。
    std::vector<std::string> extensions{};
};

// --ext を指定しないときの拡張子。.glsl などのシェーダは入れない (SPIR-V のコンパイラが BOM
// を拒否する)。
[[nodiscard]] std::vector<std::string> default_extensions();

// 引数を読む。Node 版と同じ読み方:
// - `--dry-run` / `--force` はフラグ。`--ext` は次の引数を値として読む (値が無ければ無視する)。
// - `--` で始まるそれ以外の引数は無視する。`--` で始まらない引数はディレクトリで、最後のものが
//   勝つ。
// - `--ext` の値は `,` で区切り、`.` で始まらない要素には `.` を足す (大文字小文字は変えない)。
// 失敗は InvalidArgument (ディレクトリの指定が無い、または空)。
[[nodiscard]] common::CommonExpected<Options> parse_options(
    std::span<const std::string> arguments) noexcept;

// path.extname(name).toLowerCase() と同じ。name はディレクトリを含まないファイル名。
// 最後の `.` から後ろを返す。`.` が無い・先頭にしか無い・名前が `..` のときは空。
[[nodiscard]] std::string lowercase_extension(std::string_view name);

[[nodiscard]] bool has_bom(std::string_view bytes) noexcept;

// 先頭の BOM を 1 つだけ外してから、BOM を 1 つ付けたバイト列を返す。
[[nodiscard]] std::string with_bom(std::string_view bytes);

// 出力先。text をそのまま書く (改行は呼ぶ側が入れる)。
// 借用であり、run が返るまで呼び出し側が生かしておく。
struct Console {
    std::function<void(std::string_view)> out{}; // 標準出力
    std::function<void(std::string_view)> err{}; // 標準エラー
};

// ファイルの読み書き。既定は read_file と atomic_write_file で、テストが失敗を起こすために
// 差し替える。借用であり、run が返るまで呼び出し側が生かしておく。
struct FileAccess {
    std::function<common::CommonExpected<std::string>(const std::filesystem::path&)> read{};
    std::function<common::CommonExpected<void>(const std::filesystem::path&, std::string_view)>
        write{};
};

[[nodiscard]] FileAccess default_file_access();

// 引数を読んで実行し、プロセスの終了コードを返す。
// - 0: 走査を終えた (個々のファイルの読み書きの失敗は Errors に数えるだけで、0 のまま)
// - 1: 引数の不足、ディレクトリが無い・ディレクトリでない、ディレクトリを読めない
// 失敗 (Internal) になるのは、メモリ不足など続けられないときだけ。
[[nodiscard]] common::CommonExpected<int> run(std::span<const std::string> arguments,
                                              const Console& console,
                                              const FileAccess& files) noexcept;

// 既定の読み書き (default_file_access) で実行する。
[[nodiscard]] common::CommonExpected<int> run(std::span<const std::string> arguments,
                                              const Console& console) noexcept;

} // namespace aiformat::utf8bom
