#pragma once

#include "aiformat/common/error.h"
#include "aiformat/leak/keyword_config.h"
#include "aiformat/leak_cli/console.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>

// aiformat-leak-scan の本体。移行元: scripts/env-leak-checker.mjs の CLI の部分
// (scan / list / add / remove)。GUI (serve と --port) は移していない。

namespace aiformat::leak_scan {

// 終了コード。Node 版と同じ意味: 0 は所見なし、1 はゲートを落とす所見あり (add
// の使い方の誤りも 1)、2 は使い方の誤り。 語ファイルを読めないなどの失敗は 2 にする (Node
// 版は捕まえていない例外で 1 になり、所見ありと区別できなかった)。
inline constexpr int kExitClean = 0;
inline constexpr int kExitFindings = 1;
inline constexpr int kExitFailure = 2;

// --config が無いときに使う語ファイルの名前。実行ファイルと同じディレクトリから読む
// (Node 版はスクリプトと同じディレクトリの同じ名前のファイルを読む)。
inline constexpr std::string_view kDefaultConfigFileName = "env-leak-keywords.local.json";

// 実行環境から受け取る値。テストでは値を直接入れる。
struct Environment {
    // 環境変数 LUDIARS_BASE。リポジトリのパスを省いた scan が走査するディレクトリ。
    std::optional<std::string> base_directory{};
    // --config が無いときに使う語ファイルのパス。決められなかったときは無し。
    std::optional<std::string> default_config_path{};
};

// プロセスの環境変数と実行ファイルの場所から Environment を作る。
[[nodiscard]] Environment process_environment();

// 引数 (argv[0] を除く) を解釈して実行し、終了コードを返す。出力は console にだけ書く。
// 登録語の値は、利用者が --show-content を付けたときの行の本文と、add / remove
// が引数をそのまま返す確認の 1 行 にだけ現れる。失敗の文言には現れない。
[[nodiscard]] int run(std::span<const std::string> arguments, const Environment& environment,
                      const leak_cli::Console& console) noexcept;

// 語ファイルに書き戻す JSON (末尾に改行)。Node 版の saveKeywords と同じ形:
// id と値が同じ substring の語は文字列、ほかは { id, value, match, category? }。
// categories は既定 (advisory) と違うものだけ、workspaceRoots は空でないときだけ書く。
[[nodiscard]] common::CommonExpected<std::string> serialize_keyword_config(
    const leak::KeywordConfig& config) noexcept;

} // namespace aiformat::leak_scan
