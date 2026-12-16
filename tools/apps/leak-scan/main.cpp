#include "aiformat/common/arguments.h"
#include "aiformat/leak_cli/console.h"
#include "aiformat/leak_scan/cli.h"

#include <string>
#include <vector>

// aiformat-leak-scan: scripts/env-leak-checker.mjs の CLI (scan / list / add / remove) の移植。
// 処理は cli.cpp にある。ここでは引数を UTF-8 にして渡すだけ。

// 例外は run の中の境界 (guard_boundary) が失敗に変える。標準ライブラリの確保の失敗が
// ここまで漏れたときは std::terminate で止まる (終了コード 0 にはならない)。
int main(int argc, char** argv) {
    const aiformat::leak_cli::Console console = aiformat::leak_cli::standard_console();
    const auto arguments = aiformat::common::main_arguments(argc, argv);
    if (!arguments) {
        console.print_error("aiformat-leak-scan: " + arguments.error().message);
        return aiformat::leak_scan::kExitFailure;
    }
    return aiformat::leak_scan::run(*arguments, aiformat::leak_scan::process_environment(),
                                    console);
}
