#pragma once

#include "aiformat/common/error.h"

#include <cstdint>
#include <filesystem>
#include <string>

namespace aiformat::common {

// 1 回で読むファイルの上限の既定値 (Node の readFileSync が読める上限と同じ 2 GiB - 1)。
inline constexpr std::uintmax_t kMaxReadFileBytes = 2147483647;

// ファイル全体をバイト列として読む。失敗の文言にパスを含めない。
// - FileNotFound: ファイルが無い
// - FileTooLarge: max_bytes を超える (読み込む前に拒否する。§C2.3)
// - FileReadFailed: それ以外の読み取り失敗 (ディレクトリを指した場合を含む)
[[nodiscard]] CommonExpected<std::string> read_file(
    const std::filesystem::path& path, std::uintmax_t max_bytes = kMaxReadFileBytes) noexcept;

} // namespace aiformat::common
