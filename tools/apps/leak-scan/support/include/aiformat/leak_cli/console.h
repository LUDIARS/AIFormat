#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>

// leak checker の 3 つのアプリ (aiformat-leak-scan / aiformat-public-leak-audit /
// aiformat-public-history-audit) が共有する、標準出力と標準エラーへの書き込み口。
// アプリの処理はこの型にだけ書き、テストでは文字列にためて確かめる。

namespace aiformat::leak_cli {

class Console {
public:
    using Writer = std::function<void(std::string_view bytes)>;

    Console(Writer standard_output, Writer standard_error);

    // Node の console.log(text) に当たる: text と改行を標準出力へ書く。
    void print(std::string_view text) const;
    // Node の console.error(text) に当たる: text と改行を標準エラーへ書く。
    void print_error(std::string_view text) const;

private:
    Writer standard_output_;
    Writer standard_error_;
};

// プロセスの標準出力と標準エラーへ書く Console。1 回の書き込みごとに flush する
// (Node 版と同じく、標準出力と標準エラーが書いた順に出る)。
// Windows では改行を CRLF に変えない設定にしてから返す (Node 版は LF のまま出す)。
[[nodiscard]] Console standard_console();

// 書かれた内容を文字列にためる Console (テスト用)。
class ConsoleCapture {
public:
    ConsoleCapture();

    // この ConsoleCapture にためる Console。ConsoleCapture より長く生きてもよい。
    [[nodiscard]] Console console() const;
    [[nodiscard]] const std::string& standard_output() const noexcept;
    [[nodiscard]] const std::string& standard_error() const noexcept;

private:
    struct Buffers {
        std::string standard_output{};
        std::string standard_error{};
    };

    std::shared_ptr<Buffers> buffers_;
};

} // namespace aiformat::leak_cli
