#pragma once

#include "aiformat/common/error.h"

#include <filesystem>
#include <string_view>

namespace aiformat::common {

// 設定・レポートなどの成果物の書き込みはこの関数だけを使う (§C6.8)。
// 同じディレクトリの一時ファイルに書き、flush と fsync をしてから rename で置き換える。
// 途中で失敗しても、既にあるファイルは元のまま残る。失敗の文言にパスを含めない。
[[nodiscard]] CommonExpected<void> atomic_write_file(const std::filesystem::path& path,
                                                     std::string_view bytes) noexcept;

} // namespace aiformat::common
