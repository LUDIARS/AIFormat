#include "aiformat/common/atomic_write_file.h"
#include "aiformat/common/file_io.h"
#include "aiformat/common/path_utf8.h"
#include "aiformat/testing/temp_directory.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>

namespace {

using aiformat::common::atomic_write_file;
using aiformat::common::CommonError;
using aiformat::common::path_from_utf8;
using aiformat::common::path_to_generic_utf8;
using aiformat::common::path_to_utf8;
using aiformat::common::read_file;
using aiformat::testing::TempDirectory;

[[nodiscard]] std::size_t entry_count(const std::filesystem::path& directory) {
    std::size_t count = 0;
    for (const auto& entry : std::filesystem::directory_iterator(directory)) {
        static_cast<void>(entry);
        ++count;
    }
    return count;
}

TEST(ReadFile, ReadsBytesAsTheyAre) {
    const TempDirectory directory;
    const std::string bytes("line1\r\nline2\0\xFF tail", 19);
    directory.write_file("data.bin", bytes);
    const auto read = read_file(directory.path() / "data.bin");
    ASSERT_TRUE(read.has_value());
    EXPECT_EQ(*read, bytes);
}

TEST(ReadFile, ReadsAnEmptyFile) {
    const TempDirectory directory;
    directory.write_file("empty.txt", "");
    const auto read = read_file(directory.path() / "empty.txt");
    ASSERT_TRUE(read.has_value());
    EXPECT_TRUE(read->empty());
}

TEST(ReadFile, DistinguishesMissingFilesFromOtherFailures) {
    const TempDirectory directory;
    const auto missing = read_file(directory.path() / "missing.txt");
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().code, CommonError::FileNotFound);

    const auto not_a_file = read_file(directory.path());
    ASSERT_FALSE(not_a_file.has_value());
    EXPECT_EQ(not_a_file.error().code, CommonError::FileReadFailed);
}

TEST(ReadFile, RejectsFilesOverTheLimitBeforeReading) {
    const TempDirectory directory;
    directory.write_file("big.txt", std::string(1025, 'x'));
    const auto too_large = read_file(directory.path() / "big.txt", 1024);
    ASSERT_FALSE(too_large.has_value());
    EXPECT_EQ(too_large.error().code, CommonError::FileTooLarge);
    EXPECT_TRUE(read_file(directory.path() / "big.txt", 1025).has_value());
}

// 設定ファイルはリポジトリの外に置く。失敗の文言からパスが漏れないことを確かめる。
TEST(ReadFile, FailureMessageDoesNotContainThePath) {
    const TempDirectory directory;
    const auto missing = read_file(directory.path() / "private-customer-name" / "missing.json");
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().message.find("private-customer-name"), std::string::npos);
    EXPECT_EQ(missing.error().message.find(directory.utf8()), std::string::npos);
}

TEST(AtomicWriteFile, CreatesAndReplacesAFile) {
    const TempDirectory directory;
    const std::filesystem::path target = directory.path() / "report.json";
    ASSERT_TRUE(atomic_write_file(target, "first").has_value());
    EXPECT_EQ(*read_file(target), "first");
    ASSERT_TRUE(atomic_write_file(target, "second, longer than the first").has_value());
    EXPECT_EQ(*read_file(target), "second, longer than the first");
    ASSERT_TRUE(atomic_write_file(target, "").has_value());
    EXPECT_EQ(*read_file(target), "");
    // 一時ファイルを残さない。
    EXPECT_EQ(entry_count(directory.path()), 1U);
}

TEST(AtomicWriteFile, KeepsTheOldFileWhenTheWriteFails) {
    const TempDirectory directory;
    const std::filesystem::path target = directory.path() / "missing-directory" / "report.json";
    const auto written = atomic_write_file(target, "data");
    ASSERT_FALSE(written.has_value());
    EXPECT_EQ(written.error().code, CommonError::FileWriteFailed);
    EXPECT_EQ(written.error().message.find("missing-directory"), std::string::npos);
    EXPECT_EQ(entry_count(directory.path()), 0U);

    const auto no_name = atomic_write_file(std::filesystem::path(), "data");
    ASSERT_FALSE(no_name.has_value());
    EXPECT_EQ(no_name.error().code, CommonError::InvalidArgument);
}

// §C2.13: 日本語名のディレクトリの下で、読み・書き・置き換えが往復できること。
TEST(PathUtf8, RoundTripsThroughAJapaneseDirectoryName) {
    const TempDirectory directory;
    const std::string relative = "設定フォルダ/レポート 一覧.json";
    directory.make_directory("設定フォルダ");
    const std::filesystem::path target = directory.path() / path_from_utf8(relative);

    ASSERT_TRUE(atomic_write_file(target, "一回目").has_value());
    ASSERT_TRUE(atomic_write_file(target, "二回目").has_value());
    const auto read = read_file(target);
    ASSERT_TRUE(read.has_value());
    EXPECT_EQ(*read, "二回目");

    EXPECT_EQ(path_to_generic_utf8(path_from_utf8(relative)), relative);
    EXPECT_EQ(path_to_utf8(path_from_utf8("設定フォルダ")), "設定フォルダ");
    EXPECT_TRUE(std::filesystem::exists(directory.path() / path_from_utf8("設定フォルダ")));
}

} // namespace
