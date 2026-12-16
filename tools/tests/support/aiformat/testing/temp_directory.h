#pragma once

#include "aiformat/common/path_utf8.h"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

// テスト用の一時ディレクトリ。テストごとに別の場所を作り、テストが終わると中身ごと消す。

namespace aiformat::testing {

class TempDirectory {
public:
    explicit TempDirectory(std::string_view prefix = "aiformat-test-") {
        static std::atomic<unsigned long long> counter{0};
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        const std::filesystem::path base = std::filesystem::temp_directory_path();
        for (int attempt = 0; attempt < 100; ++attempt) {
            std::string name(prefix);
            name.append(std::to_string(stamp))
                .append("-")
                .append(std::to_string(counter.fetch_add(1)));
            const std::filesystem::path candidate = base / common::path_from_utf8(name);
            std::error_code error;
            if (std::filesystem::create_directory(candidate, error) && !error) {
                path_ = candidate;
                return;
            }
        }
        ADD_FAILURE() << "cannot create a temporary directory";
    }
    TempDirectory(const TempDirectory&) = delete;
    TempDirectory& operator=(const TempDirectory&) = delete;
    TempDirectory(TempDirectory&&) = delete;
    TempDirectory& operator=(TempDirectory&&) = delete;
    ~TempDirectory() {
        std::error_code error;
        if (!path_.empty()) std::filesystem::remove_all(path_, error);
    }

    [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }
    // UTF-8 の文字列にしたパス。
    [[nodiscard]] std::string utf8() const { return common::path_to_utf8(path_); }

    // relative (UTF-8、区切りは `/`) のディレクトリを作る。
    void make_directory(std::string_view relative) const {
        std::error_code error;
        std::filesystem::create_directories(path_ / common::path_from_utf8(relative), error);
        ASSERT_FALSE(error) << "cannot create a directory in the temporary directory";
    }

    // relative (UTF-8、区切りは `/`) のファイルに bytes を書く。親ディレクトリは先に作っておく。
    void write_file(std::string_view relative, std::string_view bytes) const {
        std::ofstream stream(path_ / common::path_from_utf8(relative), std::ios::binary);
        stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        stream.close();
        ASSERT_FALSE(stream.fail()) << "cannot write a file in the temporary directory";
    }

private:
    std::filesystem::path path_;
};

} // namespace aiformat::testing
