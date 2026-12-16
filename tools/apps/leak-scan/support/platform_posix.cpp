#include "aiformat/common/path_utf8.h"
#include "platform.h"

#include <system_error>

#if defined(__linux__)
// std::filesystem だけで読める。
#elif defined(__APPLE__)
#include <mach-o/dyld.h>

#include <cstdint>
#include <string>
#else
#error "aiformat_leak_cli: executable_path は Linux と macOS だけに対応している"
#endif

namespace aiformat::leak_cli::detail {

// POSIX の標準出力にはテキストモードが無く、書いたバイト列がそのまま出る。変える設定は無い。
void prepare_standard_streams() noexcept {}

common::CommonExpected<std::filesystem::path> executable_path() {
    const auto unavailable = [] {
        return common::make_failure(common::CommonError::Internal,
                                    "Cannot locate the running executable.");
    };
#if defined(__linux__)
    std::error_code error;
    std::filesystem::path path = std::filesystem::read_symlink("/proc/self/exe", error);
    if (error || path.empty()) return unavailable();
    return path;
#elif defined(__APPLE__)
    std::uint32_t size = 0;
    // 1 回目は必要な長さだけを得る (バッファが足りないので -1 が返る)。
    static_cast<void>(_NSGetExecutablePath(nullptr, &size));
    if (size == 0) return unavailable();
    std::string buffer(size, '\0');
    if (_NSGetExecutablePath(buffer.data(), &size) != 0) return unavailable();
    buffer.resize(buffer.find('\0'));
    std::error_code error;
    std::filesystem::path path = std::filesystem::canonical(common::path_from_utf8(buffer), error);
    if (error || path.empty()) return unavailable();
    return path;
#endif
}

} // namespace aiformat::leak_cli::detail
