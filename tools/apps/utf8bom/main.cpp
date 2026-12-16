#include "aiformat/common/arguments.h"
#include "aiformat/utf8bom/utf8bom.h"

#include <cstdio>
#include <string_view>

// aiformat-utf8bom: scripts/utf8bom.mjs の移植。処理は utf8bom.cpp にあり、ここは引数を UTF-8
// にして渡し、出力を標準出力と標準エラーへ書くだけ。

namespace {

void write_to(std::FILE* stream, std::string_view text) noexcept {
    static_cast<void>(std::fwrite(text.data(), 1, text.size(), stream));
}

void write_stdout(std::string_view text) noexcept { write_to(stdout, text); }

void write_stderr(std::string_view text) noexcept { write_to(stderr, text); }

} // namespace

int main(int argc, char** argv) {
    const auto arguments = aiformat::common::main_arguments(argc, argv);
    if (!arguments) {
        write_stderr("Error: cannot read the command line arguments\n");
        return 1;
    }
    const auto exit_code = aiformat::utf8bom::run(
        *arguments, aiformat::utf8bom::Console{.out = write_stdout, .err = write_stderr});
    static_cast<void>(std::fflush(stdout));
    if (!exit_code) {
        write_stderr("Error: ");
        write_stderr(exit_code.error().message);
        write_stderr("\n");
        return 1;
    }
    return *exit_code;
}
