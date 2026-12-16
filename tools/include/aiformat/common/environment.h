#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace aiformat::common {

// 環境変数を UTF-8 で読む。未設定なら nullopt (空文字列の設定は空文字列を返す)。
[[nodiscard]] std::optional<std::string> environment_variable(std::string_view name);

} // namespace aiformat::common
