#include "aiformat/common/atomic_write_file.h"

#include "aiformat/common/boundary.h"
#include "unique_handle.h"

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>

// 一時ファイルの作成・同期・置き換えは OS ごとに違う。OS 依存の部分をこの 1 つの #if にまとめる
// (§C4.9)。
#if defined(_WIN32)

#include <windows.h>

namespace aiformat::common {
namespace {

struct FileHandleTraits {
    using Handle = HANDLE;
    static Handle invalid() noexcept { return INVALID_HANDLE_VALUE; }
    static void close(Handle handle) noexcept { static_cast<void>(CloseHandle(handle)); }
};
using UniqueFile = detail::UniqueHandle<FileHandleTraits>;

[[nodiscard]] unsigned long process_id() noexcept { return GetCurrentProcessId(); }

// 新しいファイルを作って bytes を書き、ディスクまで同期する。既にあれば失敗する。
[[nodiscard]] bool write_new_file(const std::filesystem::path& path,
                                  std::string_view bytes) noexcept {
    UniqueFile file(CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!file.valid()) return false;
    std::size_t written_total = 0;
    while (written_total < bytes.size()) {
        const std::size_t remaining = bytes.size() - written_total;
        const DWORD request = remaining > 0x40000000U ? 0x40000000U : static_cast<DWORD>(remaining);
        DWORD written = 0;
        if (WriteFile(file.get(), bytes.data() + written_total, request, &written, nullptr) == 0 ||
            written == 0) {
            return false;
        }
        written_total += written;
    }
    return FlushFileBuffers(file.get()) != 0;
}

[[nodiscard]] bool replace_file(const std::filesystem::path& from,
                                const std::filesystem::path& to) noexcept {
    return MoveFileExW(from.c_str(), to.c_str(),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

void remove_file(const std::filesystem::path& path) noexcept {
    static_cast<void>(DeleteFileW(path.c_str()));
}

} // namespace
} // namespace aiformat::common

#elif defined(__unix__) || defined(__APPLE__)

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>

namespace aiformat::common {
namespace {

struct FileDescriptorTraits {
    using Handle = int;
    static Handle invalid() noexcept { return -1; }
    static void close(Handle handle) noexcept { static_cast<void>(::close(handle)); }
};
using UniqueFile = detail::UniqueHandle<FileDescriptorTraits>;

[[nodiscard]] unsigned long process_id() noexcept { return static_cast<unsigned long>(::getpid()); }

[[nodiscard]] bool sync_descriptor(int descriptor) noexcept {
    int result = 0;
    do {
        result = ::fsync(descriptor);
    } while (result == -1 && errno == EINTR);
    return result == 0;
}

// 新しいファイルを作って bytes を書き、ディスクまで同期する。既にあれば失敗する。
[[nodiscard]] bool write_new_file(const std::filesystem::path& path,
                                  std::string_view bytes) noexcept {
    UniqueFile file(::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC,
                           S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH));
    if (!file.valid()) return false;
    std::size_t written_total = 0;
    while (written_total < bytes.size()) {
        const ssize_t written =
            ::write(file.get(), bytes.data() + written_total, bytes.size() - written_total);
        if (written < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (written == 0) return false;
        written_total += static_cast<std::size_t>(written);
    }
    return sync_descriptor(file.get());
}

[[nodiscard]] bool replace_file(const std::filesystem::path& from,
                                const std::filesystem::path& to) noexcept {
    if (std::rename(from.c_str(), to.c_str()) != 0) return false;
    // rename
    // を確定させるために、親ディレクトリも同期する。同期できないファイルシステムでは置き換えだけで終える。
    std::filesystem::path parent = to.parent_path();
    if (parent.empty()) parent = ".";
    const UniqueFile directory(::open(parent.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    if (directory.valid()) static_cast<void>(sync_descriptor(directory.get()));
    return true;
}

void remove_file(const std::filesystem::path& path) noexcept {
    static_cast<void>(::unlink(path.c_str()));
}

} // namespace
} // namespace aiformat::common

#else
#error \
    "aiformat_common: atomic_write_file.cpp はこのプラットフォームに対応していない (Windows / POSIX だけ)"
#endif

namespace aiformat::common {

namespace {

constexpr int kMaxTemporaryNameAttempts = 16;

} // namespace

CommonExpected<void> atomic_write_file(const std::filesystem::path& path,
                                       std::string_view bytes) noexcept {
    return guard_boundary(CommonError::Internal, [&]() -> CommonExpected<void> {
        if (path.empty() || !path.has_filename()) return make_failure(CommonError::InvalidArgument);

        // rename
        // が同じファイルシステムの中で済むように、一時ファイルは書き込み先と同じディレクトリに作る。
        for (int attempt = 0; attempt < kMaxTemporaryNameAttempts; ++attempt) {
            std::filesystem::path temporary = path;
            temporary += ".tmp-" + std::to_string(process_id()) + "-" + std::to_string(attempt);
            std::error_code exists_error;
            if (std::filesystem::exists(std::filesystem::symlink_status(temporary, exists_error)))
                continue;

            if (!write_new_file(temporary, bytes)) {
                remove_file(temporary);
                return make_failure(CommonError::FileWriteFailed);
            }
            if (!replace_file(temporary, path)) {
                remove_file(temporary);
                return make_failure(CommonError::FileWriteFailed);
            }
            return {};
        }
        return make_failure(CommonError::FileWriteFailed);
    });
}

} // namespace aiformat::common
