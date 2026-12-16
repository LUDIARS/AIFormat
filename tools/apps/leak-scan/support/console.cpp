#include "aiformat/leak_cli/console.h"

#include "platform.h"

#include <cstdio>
#include <utility>

namespace aiformat::leak_cli {

namespace {

// 標準出力・標準エラーへ直接書くのは、アプリの出力口であるここだけ (§C8.4 の CLI の例外)。
// 書き込みの失敗 (読み手が閉じたパイプなど) は無視する。終了コードは検査の結果のまま返す。
void write_all(std::FILE* stream, std::string_view bytes) {
    static_cast<void>(std::fwrite(bytes.data(), 1, bytes.size(), stream));
    static_cast<void>(std::fflush(stream));
}

[[nodiscard]] std::string with_newline(std::string_view text) {
    std::string line;
    line.reserve(text.size() + 1);
    line.append(text).push_back('\n');
    return line;
}

} // namespace

Console::Console(Writer standard_output, Writer standard_error)
    : standard_output_(std::move(standard_output)), standard_error_(std::move(standard_error)) {}

void Console::print(std::string_view text) const {
    if (standard_output_) standard_output_(with_newline(text));
}

void Console::print_error(std::string_view text) const {
    if (standard_error_) standard_error_(with_newline(text));
}

Console standard_console() {
    detail::prepare_standard_streams();
    return Console{[](std::string_view bytes) { write_all(stdout, bytes); },
                   [](std::string_view bytes) { write_all(stderr, bytes); }};
}

ConsoleCapture::ConsoleCapture() : buffers_(std::make_shared<Buffers>()) {}

Console ConsoleCapture::console() const {
    return Console{
        [buffers = buffers_](std::string_view bytes) { buffers->standard_output.append(bytes); },
        [buffers = buffers_](std::string_view bytes) { buffers->standard_error.append(bytes); }};
}

const std::string& ConsoleCapture::standard_output() const noexcept {
    return buffers_->standard_output;
}

const std::string& ConsoleCapture::standard_error() const noexcept {
    return buffers_->standard_error;
}

} // namespace aiformat::leak_cli
