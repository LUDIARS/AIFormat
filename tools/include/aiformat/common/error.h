#pragma once

#include "aiformat/common/expected.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace aiformat::common {

// aiformat_common の失敗の種類 (§C5.1)。
enum class CommonError : std::uint8_t {
    InvalidArgument,
    FileNotFound,
    FileReadFailed,
    FileTooLarge,
    FileWriteFailed,
    InvalidJson,
    InvalidText,
    DigestFailed,
    ProcessStartFailed,
    ProcessTimedOut,
    ProcessOutputLimitExceeded,
    ProcessTerminated,
    ProcessIoFailed,
    Internal,
};

[[nodiscard]] std::string_view to_string(CommonError error) noexcept;

// 失敗の種類と、利用者に見せる文言の組。
//
// 規約 (§C5.1) のエラー型は enum だが、移行元の Node 版は文言に可変の情報 (何番目の語か、git の
// stderr など) を 載せ、それが監査レポートの errors[].message に出る。その振る舞いを保つために enum
// に文言を添えて返す。 分岐には code を使い、message は表示にだけ使う。message
// に登録語の値や設定ファイルのパスを入れてはならない。
template <class Code>
struct Failure {
    Code code{};
    std::string message{};
};

using CommonFailure = Failure<CommonError>;

template <class T>
using CommonExpected = Expected<T, CommonFailure>;

// 文言を省いたときは to_string(code) を文言にする。
[[nodiscard]] Unexpected<CommonFailure> make_failure(CommonError code);
[[nodiscard]] Unexpected<CommonFailure> make_failure(CommonError code, std::string message);

} // namespace aiformat::common
