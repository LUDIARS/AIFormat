#pragma once

#include "aiformat/leak/error.h"
#include "aiformat/leak/keyword_config.h"

#include <string>
#include <string_view>

// aiformat_leak の中で共有する、語の照合とハッシュの補助。

namespace aiformat::leak::detail {

// SHA-256(小文字にした value) の 16 進の先頭 12 桁。id とラベルの元になる。
[[nodiscard]] LeakExpected<std::string> private_value_digest(std::string_view value);

// 小文字にした text に、小文字にした語が出るか。
// Token のときは、語の直前と直後が語の一部になる文字 (Unicode の文字・数字と `_`)
// でない出現だけを数える。
[[nodiscard]] bool includes_keyword(std::string_view lowercase_text,
                                    std::string_view lowercase_value, KeywordMatch match) noexcept;

// common の失敗を aiformat_leak の失敗に変える。
[[nodiscard]] LeakFailure to_leak_failure(LeakError code, const common::CommonFailure& failure);

} // namespace aiformat::leak::detail
