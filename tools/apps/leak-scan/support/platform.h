#pragma once

#include "aiformat/common/error.h"

#include <filesystem>

// OS ごとに実装が分かれる部分 (§C4.9)。実体は platform_posix.cpp / platform_win.cpp。

namespace aiformat::leak_cli::detail {

// 標準出力と標準エラーを、書いたバイト列がそのまま出る状態にする。
void prepare_standard_streams() noexcept;

// 実行中のプログラムの実行ファイルのパス。
[[nodiscard]] common::CommonExpected<std::filesystem::path> executable_path();

} // namespace aiformat::leak_cli::detail
