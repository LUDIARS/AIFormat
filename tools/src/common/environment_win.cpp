#include "aiformat/common/environment.h"
#include "wide_string.h"

#include <windows.h>

#include <string>

namespace aiformat::common {

std::optional<std::string> environment_variable(std::string_view name) {
    if (name.empty() || name.find('\0') != std::string_view::npos) return std::nullopt;
    const std::wstring key = detail::widen(name);
    std::wstring value;
    // 読んでいる間に値が変わると必要な長さも変わるので、足りる長さになるまで繰り返す。
    for (int attempt = 0; attempt < 4; ++attempt) {
        SetLastError(ERROR_SUCCESS);
        const DWORD needed =
            GetEnvironmentVariableW(key.c_str(), value.data(), static_cast<DWORD>(value.size()));
        if (needed == 0) {
            if (GetLastError() == ERROR_ENVVAR_NOT_FOUND) return std::nullopt;
            return std::string();
        }
        if (needed < value.size()) {
            value.resize(needed);
            return detail::narrow_utf8(value);
        }
        value.assign(needed, L'\0');
    }
    return std::nullopt;
}

} // namespace aiformat::common
