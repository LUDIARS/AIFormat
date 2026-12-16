#include "aiformat/common/environment.h"

#include <cstdlib>
#include <string>

namespace aiformat::common {

std::optional<std::string> environment_variable(std::string_view name) {
    if (name.empty() || name.find('\0') != std::string_view::npos) return std::nullopt;
    const std::string key(name);
    // このライブラリは環境変数を書き換えない。読むだけなら競合しない。
    // NOLINTNEXTLINE(concurrency-mt-unsafe): 環境変数は読むだけで書き換えない (§C6.6)
    const char* value = std::getenv(key.c_str());
    if (value == nullptr) return std::nullopt;
    return std::string(value);
}

} // namespace aiformat::common
