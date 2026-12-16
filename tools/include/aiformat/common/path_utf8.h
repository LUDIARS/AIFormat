#pragma once

#include <filesystem>
#include <string>
#include <string_view>

// std::string (UTF-8) と std::filesystem::path の相互変換はここだけを通す (§C2.13)。
// std::filesystem::path(std::string) は Windows で ANSI コードページとして解釈されるので使わない。

namespace aiformat::common {

[[nodiscard]] std::filesystem::path path_from_utf8(std::string_view utf8);

// ネイティブの区切りのまま UTF-8 にする。
[[nodiscard]] std::string path_to_utf8(const std::filesystem::path& path);

// 区切りを `/` にそろえた UTF-8 にする (リポジトリ相対パスの表示と照合に使う)。
[[nodiscard]] std::string path_to_generic_utf8(const std::filesystem::path& path);

} // namespace aiformat::common
