#pragma once

#include "aiformat/common/error.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// コマンドライン引数の読み取りの補助。

namespace aiformat::common {

// main の引数を UTF-8 の配列にする (argv[0] は含めない)。
// Windows では argv (ANSI コードページ) を使わず、プロセスのコマンドライン (UTF-16) から作り直す。
[[nodiscard]] CommonExpected<std::vector<std::string>> main_arguments(int argc,
                                                                      char** argv) noexcept;

// JavaScript の Number.MAX_SAFE_INTEGER。Node 版の CLI が受け付けた整数の上限。
inline constexpr std::uint64_t kMaxSafeInteger = 9007199254740991;

// 10 進の非負整数だけを受け付ける (/^\d+$/ かつ kMaxSafeInteger
// 以下)。符号・空白・小数・指数は失敗。
[[nodiscard]] CommonExpected<std::uint64_t> parse_non_negative_integer(
    std::string_view text) noexcept;

// 引数を先頭から順に読む。
class ArgumentCursor {
public:
    explicit ArgumentCursor(std::vector<std::string> arguments) noexcept;

    [[nodiscard]] bool done() const noexcept;
    // 次の引数を返して 1 つ進む。done() のときは呼ばない。
    [[nodiscard]] const std::string& next() noexcept;
    // option の値として次の引数を返して 1 つ進む。無ければ InvalidArgument ("<option> requires a
    // value.")。
    [[nodiscard]] CommonExpected<std::string> value_for(std::string_view option);

private:
    std::vector<std::string> arguments_;
    std::size_t position_ = 0;
};

} // namespace aiformat::common
