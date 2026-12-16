#pragma once

#include <string_view>

// 走査しないパスの判定のうち、scanner.cpp と path_filter.cpp が共有する部分。

namespace aiformat::leak::detail {

[[nodiscard]] bool is_ignored_directory(std::string_view name) noexcept;
[[nodiscard]] std::string_view posix_basename(std::string_view path) noexcept;
[[nodiscard]] std::string_view posix_extname(std::string_view path) noexcept;
// ファイル名・拡張子で走査の対象から外すか (`.env*`、ロックファイル、バイナリの拡張子など)。
[[nodiscard]] bool should_ignore_file(std::string_view relative_path);

} // namespace aiformat::leak::detail
