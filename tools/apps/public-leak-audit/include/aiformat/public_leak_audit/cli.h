#pragma once

#include "aiformat/leak_cli/console.h"
#include "aiformat/public_leak_audit/audit.h"

#include <span>
#include <string>

// aiformat-public-leak-audit の本体。移行元: scripts/github-public-leak-audit.mjs の main。

namespace aiformat::public_leak_audit {

// 終了コード。0 は所見なし、1 はゲートを落とす所見あり、2
// は使い方の誤りか、監査を終えられなかった。
inline constexpr int kExitClean = 0;
inline constexpr int kExitFindings = 1;
inline constexpr int kExitFailure = 2;

// 引数 (argv[0] を除く) を解釈して実行し、終了コードを返す。出力は console にだけ書く。
[[nodiscard]] int run(std::span<const std::string> arguments, const AuditDependencies& dependencies,
                      const leak_cli::Console& console) noexcept;

} // namespace aiformat::public_leak_audit
