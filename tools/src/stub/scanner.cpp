#include "aiformat/stub/scanner.h"

#include "aiformat/common/arguments.h"
#include "aiformat/common/boundary.h"
#include "aiformat/common/error.h"
#include "marker.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace aiformat::stub {
namespace {

bool source_file(std::string_view path) noexcept {
    if (path.starts_with('"') && path.ends_with('"')) path.remove_suffix(1);
    for (const std::string_view ext :
         {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".js", ".mjs", ".cjs", ".jsx",
          ".ts", ".tsx", ".rs", ".py"}) {
        if (path.ends_with(ext)) return true;
    }
    return false;
}

struct Hunk {
    std::uint64_t line = 0;
    std::uint64_t remaining = 0;
};

// @@ -旧範囲 +開始[,行数] @@ の新しい側だけを数える。行数の省略は 1 行。
bool read_hunk(std::string_view header, Hunk& hunk) noexcept {
    const auto plus = header.find(" +");
    if (plus == std::string_view::npos) return false;
    header.remove_prefix(plus + 2);
    const auto end = header.find(" @@");
    if (end == std::string_view::npos) return false;
    const auto range = header.substr(0, end);
    const auto comma = range.find(',');
    const auto start = common::parse_non_negative_integer(range.substr(0, comma));
    const auto count = common::parse_non_negative_integer(
        comma == std::string_view::npos ? "1" : range.substr(comma + 1));
    if (!start || !count || (*start == 0 && *count != 0)) return false;
    hunk = Hunk{.line = *start, .remaining = *count};
    return true;
}

common::CommonExpected<std::vector<Finding>> scan(std::string_view patch) {
    std::vector<Finding> findings;
    std::string_view path;
    bool selected = false;
    Hunk hunk;
    while (!patch.empty()) {
        const auto end = patch.find('\n');
        const auto row = patch.substr(0, end);
        patch.remove_prefix(end == std::string_view::npos ? patch.size() : end + 1);
        if (row.starts_with("diff --git ")) {
            path = {};
            selected = false;
        } else if (row.starts_with("+++ ")) {
            path = row.substr(4);
            if (path.ends_with('\t')) path.remove_suffix(1);
            selected = source_file(path);
        } else if (row.starts_with("@@ ")) {
            if (path.empty() || hunk.remaining != 0 || !read_hunk(row, hunk)) {
                return common::make_failure(common::CommonError::InvalidText, "Invalid git hunk.");
            }
        } else if (row.starts_with('>') || row.starts_with(' ')) {
            if (hunk.remaining == 0) {
                return common::make_failure(common::CommonError::InvalidText,
                                            "Unexpected git diff line.");
            }
            if (selected && row.front() == '>') {
                const auto kind = first_marker(row.substr(1));
                if (!kind.empty())
                    findings.push_back(Finding{std::string(path), hunk.line, std::string(kind)});
            }
            ++hunk.line;
            --hunk.remaining;
        }
    }
    if (hunk.remaining != 0)
        return common::make_failure(common::CommonError::InvalidText, "Incomplete git hunk.");
    return findings;
}

} // namespace

common::CommonExpected<std::vector<Finding>> scan_patch(std::string_view patch) noexcept {
    return common::guard_boundary(common::CommonError::Internal, [&] { return scan(patch); });
}

} // namespace aiformat::stub
