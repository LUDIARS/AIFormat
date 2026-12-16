#pragma once

#include "aiformat/common/error.h"

#include <chrono>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

// 外部プロセス (git / gh) の実行 (RULE_CODE §13)。shell
// を介さず、引数は配列のまま子プロセスへ渡す。

namespace aiformat::common {

// stdout / stderr それぞれの上限の既定値。超えたら子プロセスを止めて失敗にする。
inline constexpr std::size_t kDefaultMaxProcessOutputBytes = std::size_t{256} * 1024 * 1024;

struct ProcessOptions {
    // 子プロセスの作業ディレクトリ (UTF-8)。必須。呼び出し元の cwd に依存させない。
    std::string working_directory{};
    std::chrono::milliseconds timeout = std::chrono::seconds{120};
    std::size_t max_output_bytes = kDefaultMaxProcessOutputBytes;
};

struct ProcessResult {
    int exit_code = 0;
    std::string standard_output{}; // バイト列のまま (UTF-8 とは限らない)
    std::string standard_error{};
};

// program を PATH から探して起動し、終了まで待つ。stdin は空 (すぐ EOF)、環境変数は引き継ぐ。
// 0 以外の終了コードは失敗ではなく ProcessResult で返す。失敗になるのは次の場合:
// - InvalidArgument: program や working_directory が空、引数に NUL がある
// - ProcessStartFailed: 起動できない (実行ファイルが無い、作業ディレクトリが無いなど)
// - ProcessTimedOut: timeout までに終わらない (子プロセスは止める)
// - ProcessOutputLimitExceeded: 出力が max_output_bytes を超えた (子プロセスは止める)
// - ProcessTerminated: シグナルなどで異常終了し、終了コードが無い
// - ProcessIoFailed: パイプの読み取りなど、起動後の OS の失敗
[[nodiscard]] CommonExpected<ProcessResult> run_process(std::string_view program,
                                                        std::span<const std::string> arguments,
                                                        const ProcessOptions& options) noexcept;

} // namespace aiformat::common
