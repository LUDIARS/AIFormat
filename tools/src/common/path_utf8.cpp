#include "aiformat/common/path_utf8.h"

#include <filesystem>
#include <string>
#include <string_view>

#if defined(_WIN32)

#include "aiformat/common/narrow.h"
#include "wide_string.h"

#include <windows.h>

#include <optional>
#include <stdexcept>

namespace aiformat::common {

namespace detail {

std::wstring widen(std::string_view utf8) {
    if (utf8.empty()) return {};
    const std::optional<int> checked_size = narrow<int>(utf8.size());
    if (!checked_size) throw std::invalid_argument("text is too long");
    const int input_size = *checked_size;
    const int wide_size =
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), input_size, nullptr, 0);
    if (wide_size <= 0) throw std::invalid_argument("text is not valid UTF-8");
    std::wstring wide(static_cast<std::size_t>(wide_size), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), input_size, wide.data(),
                            wide_size) != wide_size) {
        throw std::invalid_argument("text is not valid UTF-8");
    }
    return wide;
}

std::string narrow_utf8(std::wstring_view wide) {
    if (wide.empty()) return {};
    const std::optional<int> checked_size = narrow<int>(wide.size());
    if (!checked_size) throw std::invalid_argument("text is too long");
    const int input_size = *checked_size;
    const int utf8_size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(),
                                              input_size, nullptr, 0, nullptr, nullptr);
    if (utf8_size <= 0) throw std::invalid_argument("text is not valid UTF-16");
    std::string utf8(static_cast<std::size_t>(utf8_size), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), input_size, utf8.data(),
                            utf8_size, nullptr, nullptr) != utf8_size) {
        throw std::invalid_argument("text is not valid UTF-16");
    }
    return utf8;
}

} // namespace detail

std::filesystem::path path_from_utf8(std::string_view utf8) {
    return std::filesystem::path(detail::widen(utf8));
}

std::string path_to_utf8(const std::filesystem::path& path) {
    return detail::narrow_utf8(path.native());
}

std::string path_to_generic_utf8(const std::filesystem::path& path) {
    return detail::narrow_utf8(path.generic_wstring());
}

} // namespace aiformat::common

#elif defined(__unix__) || defined(__APPLE__)

namespace aiformat::common {

// POSIX のパスはバイト列で、そのまま UTF-8 として扱う。
std::filesystem::path path_from_utf8(std::string_view utf8) {
    return std::filesystem::path(std::string(utf8));
}

std::string path_to_utf8(const std::filesystem::path& path) { return path.native(); }

std::string path_to_generic_utf8(const std::filesystem::path& path) {
    return path.generic_string();
}

} // namespace aiformat::common

#else
#error \
    "aiformat_common: path_utf8.cpp はこのプラットフォームに対応していない (Windows / POSIX だけ)"
#endif
