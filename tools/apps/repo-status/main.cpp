#include "aiformat/common/arguments.h"
#include "aiformat/common/environment.h"
#include "aiformat/repo_status/repo_status.h"

#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

// aiformat-repo-status: scripts/repo-status.mjs の移植。処理は repo_status.cpp にあり、ここは
// 引数と環境変数 LUDIARS_BASE を UTF-8 で読んで渡し、出力を標準出力と標準エラーへ書くだけ。

namespace {

void write_to(std::FILE* stream, std::string_view text) noexcept {
    static_cast<void>(std::fwrite(text.data(), 1, text.size(), stream));
}

void write_stdout(std::string_view text) noexcept { write_to(stdout, text); }

void write_stderr(std::string_view text) noexcept { write_to(stderr, text); }

// main の中身。例外は main で受ける。
[[nodiscard]] int run_main(int argc, char** argv) {
    const auto arguments = aiformat::common::main_arguments(argc, argv);
    if (!arguments) {
        write_stderr("Error: cannot read the command line arguments\n");
        return 1;
    }
    const std::optional<std::string> configured_root =
        aiformat::common::environment_variable(aiformat::repo_status::kWorkspaceRootVariable);
    const auto exit_code = aiformat::repo_status::run(
        *arguments, configured_root ? std::string_view(*configured_root) : std::string_view{},
        aiformat::repo_status::Console{.out = write_stdout, .err = write_stderr});
    static_cast<void>(std::fflush(stdout));
    if (!exit_code) {
        write_stderr("Error: ");
        write_stderr(exit_code.error().message);
        write_stderr("\n");
        return 1;
    }
    return *exit_code;
}

} // namespace

int main(int argc, char** argv) {
    try {
        return run_main(argc, argv);
    } catch (...) {
        // environment_variable などが投げる例外 (メモリ不足) をプロセスの境界で受ける (§C5.3)。
        write_stderr("Error: unexpected internal failure\n");
        return 1;
    }
}
