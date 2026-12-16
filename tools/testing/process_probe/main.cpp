#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

// run_process のテスト用の子プロセス。第 1 引数で動作を選ぶ。
//   args <a> <b> ...     残りの引数を 1 つ 1 行で stdout に出す
//   exit <code>          何も出さずに <code> で終わる
//   fail <code> <text>   <text> を stderr に出して <code> で終わる
//   sleep <milliseconds> 指定の時間だけ待ってから 0 で終わる
//   spam <bytes>         <bytes> バイトを stdout と stderr の両方に出す
//   cwd                  作業ディレクトリを stdout に出す
//   stdin                stdin を EOF まで読み、読めたバイト数を stdout に出す

namespace {

[[nodiscard]] long parse_number(const char* text) noexcept {
    char* end = nullptr;
    const long value = std::strtol(text, &end, 10);
    return end == text ? 0 : value;
}

void write_bytes(std::FILE* stream, std::size_t count, char fill) {
    const std::string chunk(4096, fill);
    while (count > 0) {
        const std::size_t size = count < chunk.size() ? count : chunk.size();
        if (std::fwrite(chunk.data(), 1, size, stream) != size) return;
        count -= size;
    }
    static_cast<void>(std::fflush(stream));
}

} // namespace

int main(int argc, char** argv) {
    const std::vector<std::string_view> arguments(argv + (argc > 0 ? 1 : 0), argv + argc);
    if (arguments.empty()) return 64;
    const std::string_view mode = arguments.front();

    if (mode == "args") {
        for (std::size_t index = 1; index < arguments.size(); ++index) {
            static_cast<void>(
                std::fwrite(arguments[index].data(), 1, arguments[index].size(), stdout));
            static_cast<void>(std::fputc('\n', stdout));
        }
        return 0;
    }
    if (mode == "exit" && arguments.size() == 2)
        return static_cast<int>(parse_number(arguments[1].data()));
    if (mode == "fail" && arguments.size() == 3) {
        static_cast<void>(std::fwrite(arguments[2].data(), 1, arguments[2].size(), stderr));
        return static_cast<int>(parse_number(arguments[1].data()));
    }
    if (mode == "sleep" && arguments.size() == 2) {
        std::this_thread::sleep_for(std::chrono::milliseconds(parse_number(arguments[1].data())));
        return 0;
    }
    if (mode == "spam" && arguments.size() == 2) {
        const auto count = static_cast<std::size_t>(parse_number(arguments[1].data()));
        // 片方のパイプだけを読む実装だと、もう片方が詰まって終わらなくなる。両方に同じ量を出して確かめる。
        write_bytes(stderr, count, 'e');
        write_bytes(stdout, count, 'o');
        return 0;
    }
    if (mode == "cwd") {
        std::error_code error;
        const std::string current = std::filesystem::current_path(error).string();
        static_cast<void>(std::fwrite(current.data(), 1, current.size(), stdout));
        return error ? 1 : 0;
    }
    if (mode == "stdin") {
        std::size_t total = 0;
        char buffer[256];
        while (true) {
            const std::size_t count = std::fread(buffer, 1, sizeof(buffer), stdin);
            if (count == 0) break;
            total += count;
        }
        static_cast<void>(std::fprintf(stdout, "%zu", total));
        return 0;
    }
    return 64;
}
