#include "aiformat/leak_cli/paths.h"

#include "aiformat/common/boundary.h"
#include "aiformat/common/path_utf8.h"
#include "platform.h"

#include <cstddef>
#include <filesystem>
#include <system_error>
#include <utility>

namespace aiformat::leak_cli {

namespace {

using common::CommonError;
using common::CommonExpected;

// Windows (区切りが `\`) かどうか。OS のマクロを使わずに、標準ライブラリの区切りで決める。
inline constexpr bool kWindowsPaths = std::filesystem::path::preferred_separator != '/';

[[nodiscard]] CommonExpected<std::string> resolve_checked(std::string_view path) {
    const auto failed = [] {
        return common::make_failure(CommonError::InvalidArgument, "Cannot resolve the path.");
    };
    std::error_code error;
    std::filesystem::path absolute =
        path.empty() ? std::filesystem::current_path(error)
                     : std::filesystem::absolute(common::path_from_utf8(path), error);
    if (error) return failed();
    absolute = absolute.lexically_normal();
    // path.resolve は末尾の区切りを落とす (ルートそのものは残す)。
    if (!absolute.has_filename() && absolute.has_relative_path()) absolute = absolute.parent_path();
    return common::path_to_utf8(absolute);
}

} // namespace

CommonExpected<std::string> resolve_path(std::string_view path) noexcept {
    return common::guard_boundary(CommonError::Internal, [&] { return resolve_checked(path); });
}

bool path_exists(std::string_view path) {
    std::error_code error;
    return std::filesystem::exists(common::path_from_utf8(path), error) && !error;
}

std::string join_path(std::string_view directory, std::string_view name) {
    return common::path_to_utf8(common::path_from_utf8(directory) / common::path_from_utf8(name));
}

std::string_view base_name(std::string_view path) noexcept {
    const auto is_separator = [](char character) noexcept {
        return character == '/' || (kWindowsPaths && character == '\\');
    };
    // Windows では先頭のドライブ (`C:`) を名前に含めない。
    if (kWindowsPaths && path.size() >= 2 && path[1] == ':') path.remove_prefix(2);
    std::size_t end = path.size();
    while (end > 0 && is_separator(path[end - 1])) --end;
    std::size_t begin = end;
    while (begin > 0 && !is_separator(path[begin - 1])) --begin;
    return path.substr(begin, end - begin);
}

CommonExpected<std::string> executable_directory() noexcept {
    return common::guard_boundary(CommonError::Internal, [&]() -> CommonExpected<std::string> {
        CommonExpected<std::filesystem::path> executable = detail::executable_path();
        if (!executable) return common::Unexpected(std::move(executable).error());
        return common::path_to_utf8(executable->parent_path());
    });
}

} // namespace aiformat::leak_cli
