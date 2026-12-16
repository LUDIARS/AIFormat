#include "aiformat/common/file_io.h"

#include "aiformat/common/boundary.h"

#include <array>
#include <cstddef>
#include <fstream>
#include <string>
#include <system_error>

namespace aiformat::common {

CommonExpected<std::string> read_file(const std::filesystem::path& path,
                                      std::uintmax_t max_bytes) noexcept {
    return guard_boundary(CommonError::Internal, [&]() -> CommonExpected<std::string> {
        std::error_code status_error;
        const std::filesystem::file_status status = std::filesystem::status(path, status_error);
        if (status.type() == std::filesystem::file_type::not_found) {
            return make_failure(CommonError::FileNotFound);
        }
        if (status_error || !std::filesystem::is_regular_file(status)) {
            return make_failure(CommonError::FileReadFailed);
        }

        // 大きさを先に調べて、上限を超えるファイルは読み込む前に拒否する (§C2.3)。
        std::error_code size_error;
        const std::uintmax_t declared_size = std::filesystem::file_size(path, size_error);
        if (!size_error && declared_size > max_bytes)
            return make_failure(CommonError::FileTooLarge);

        std::ifstream stream(path, std::ios::binary);
        if (!stream.is_open()) return make_failure(CommonError::FileReadFailed);

        std::string bytes;
        if (!size_error) bytes.reserve(static_cast<std::size_t>(declared_size));
        std::array<char, 65536> chunk{};
        while (stream) {
            stream.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
            const std::streamsize read_count = stream.gcount();
            if (read_count <= 0) break;
            const auto read_size = static_cast<std::size_t>(read_count);
            // 読んでいる間に大きくなったファイルも上限で止める。
            if (read_size > max_bytes || bytes.size() > max_bytes - read_size) {
                return make_failure(CommonError::FileTooLarge);
            }
            bytes.append(chunk.data(), read_size);
        }
        if (stream.bad()) return make_failure(CommonError::FileReadFailed);
        return bytes;
    });
}

} // namespace aiformat::common
