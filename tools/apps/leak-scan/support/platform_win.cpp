#include "aiformat/common/narrow.h"
#include "platform.h"

#include <fcntl.h>
#include <io.h>
#include <windows.h>

#include <cstdio>
#include <string>

namespace aiformat::leak_cli::detail {

// Windows の標準出力は既定でテキストモードで、`\n` を `\r\n` に変える。Node 版は LF
// のまま出すので、 バイナリモードにして揃える。
void prepare_standard_streams() noexcept {
    static_cast<void>(_setmode(_fileno(stdout), _O_BINARY));
    static_cast<void>(_setmode(_fileno(stderr), _O_BINARY));
}

common::CommonExpected<std::filesystem::path> executable_path() {
    const auto unavailable = [] {
        return common::make_failure(common::CommonError::Internal,
                                    "Cannot locate the running executable.");
    };
    std::wstring buffer(MAX_PATH, L'\0');
    // 長いパスではバッファが足りず切り詰められる。足りる長さになるまで広げる。
    for (int attempt = 0; attempt < 8; ++attempt) {
        const auto capacity = common::narrow<DWORD>(buffer.size());
        if (!capacity) return unavailable();
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), *capacity);
        if (length == 0) return unavailable();
        if (length < *capacity) {
            buffer.resize(length);
            std::filesystem::path path;
            path.assign(buffer);
            return path;
        }
        buffer.assign(buffer.size() * 2, L'\0');
    }
    return unavailable();
}

} // namespace aiformat::leak_cli::detail
