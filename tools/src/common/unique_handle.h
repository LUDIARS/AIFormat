#pragma once

#include <utility>

// OS のハンドル (ファイル記述子、HANDLE など) を 1 つ所有する RAII 型 (§C6.2)。

namespace aiformat::common::detail {

// Traits は次を持つ:
//   using Handle = <ハンドルの型>;
//   static Handle invalid() noexcept;          // 無効値
//   static void close(Handle handle) noexcept; // 解放
template <class Traits>
class UniqueHandle {
public:
    using Handle = typename Traits::Handle;

    UniqueHandle() noexcept = default;
    explicit UniqueHandle(Handle handle) noexcept : handle_(handle) {}
    UniqueHandle(const UniqueHandle&) = delete;
    UniqueHandle& operator=(const UniqueHandle&) = delete;
    UniqueHandle(UniqueHandle&& other) noexcept
        : handle_(std::exchange(other.handle_, Traits::invalid())) {}
    UniqueHandle& operator=(UniqueHandle&& other) noexcept {
        if (this != &other) reset(std::exchange(other.handle_, Traits::invalid()));
        return *this;
    }
    ~UniqueHandle() { reset(); }

    [[nodiscard]] bool valid() const noexcept { return handle_ != Traits::invalid(); }
    [[nodiscard]] Handle get() const noexcept { return handle_; }
    void reset(Handle handle = Traits::invalid()) noexcept {
        if (valid()) Traits::close(handle_);
        handle_ = handle;
    }

private:
    Handle handle_ = Traits::invalid();
};

} // namespace aiformat::common::detail
