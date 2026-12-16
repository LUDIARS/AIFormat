#pragma once

#include "aiformat/leak/github_repositories.h"
#include "aiformat/leak_cli/console.h"

#include <span>
#include <string>

// aiformat-public-history-audit の本体。移行元: scripts/github-public-history-audit.mjs の main。
// 監査そのもの (audit_published_history) は aiformat_leak にある。

namespace aiformat::public_history_audit {

// 終了コード。0 は所見なし、1 は所見あり、2 は使い方の誤りか、監査を終えられなかった。
inline constexpr int kExitClean = 0;
inline constexpr int kExitFindings = 1;
inline constexpr int kExitFailure = 2;

// 外部コマンドの差し替え。テストでは gh を偽の実行関数にする。
struct Dependencies {
    leak::CommandRunner command_runner{}; // 空なら leak::run_command (git / gh を起動する)
};

// 引数 (argv[0] を除く) を解釈して実行し、終了コードを返す。出力は console にだけ書く。
// 出力・レポート・失敗の文言に、登録語の値とコミットメッセージの本文は現れない。
[[nodiscard]] int run(std::span<const std::string> arguments, const Dependencies& dependencies,
                      const leak_cli::Console& console) noexcept;

} // namespace aiformat::public_history_audit
