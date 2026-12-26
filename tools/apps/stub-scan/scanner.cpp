#include "aiformat/stub_scan/scanner.h"

#include "aiformat/common/arguments.h"
#include "aiformat/common/boundary.h"
#include "marker.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace aiformat::stub_scan {
namespace {

struct Range {
    std::uint64_t line = 0;
    std::uint64_t remaining = 0;
};

[[nodiscard]] bool read_range(std::string_view text, Range& range) noexcept {
    const auto comma = text.find(',');
    const auto line = common::parse_non_negative_integer(text.substr(0, comma));
    if (!line) return false;
    range = {.line = *line, .remaining = 1};
    if (comma != std::string_view::npos) {
        const auto count = common::parse_non_negative_integer(text.substr(comma + 1));
        if (!count) return false;
        range.remaining = *count;
    }
    return range.line != 0 || range.remaining == 0;
}

struct Hunk {
    Range before{};
    Range after{};

    [[nodiscard]] bool active() const noexcept {
        return before.remaining != 0 || after.remaining != 0;
    }

    [[nodiscard]] bool start(std::string_view header) noexcept {
        constexpr std::string_view kPrefix = "@@ -";
        if (!header.starts_with(kPrefix)) return false;
        header.remove_prefix(kPrefix.size());
        const auto split = header.find(" +");
        if (split == std::string_view::npos || !read_range(header.substr(0, split), before))
            return false;
        header.remove_prefix(split + 2);
        const auto end = header.find(" @@");
        return end != std::string_view::npos && read_range(header.substr(0, end), after);
    }

    [[nodiscard]] bool consume(std::string_view line) noexcept {
        const bool old_line = line.starts_with('-') || line.starts_with(' ');
        const bool new_line = line.starts_with('+') || line.starts_with(' ');
        if ((!old_line && !new_line) || (old_line && before.remaining == 0) ||
            (new_line && after.remaining == 0))
            return false;
        if (old_line) --before.remaining;
        if (new_line) {
            --after.remaining;
            ++after.line;
        }
        return true;
    }
};

using Result = common::CommonExpected<std::vector<Finding>>;

[[nodiscard]] Result invalid_patch() {
    return common::make_failure(common::CommonError::InvalidText,
                                "Invalid or incomplete Git patch.");
}

[[nodiscard]] Result scan_patch(std::string_view patch) {
    std::vector<Finding> findings;
    std::string_view path;
    Hunk hunk;
    while (!patch.empty()) {
        const auto end = patch.find('\n');
        const auto line = patch.substr(0, end);
        patch.remove_prefix(end == std::string_view::npos ? patch.size() : end + 1);
        if (line.starts_with("\\ ")) continue; // 改行なしの注記はどちらの行数にも含まない。
        // 追加された本文も +++ で始まり得るので、区間内ではヘッダを探さない。
        if (hunk.active()) {
            const auto number = hunk.after.line;
            if (!hunk.consume(line)) return invalid_patch();
            if (!line.starts_with('+')) continue;
            const auto kind = marker(line.substr(1));
            if (!kind.empty()) {
                findings.push_back(
                    {.path = std::string(path), .line = number, .kind = std::string(kind)});
            }
        } else if (line.starts_with("diff --git ")) {
            path = {};
        } else if (line.starts_with("+++ ")) {
            path = line.substr(4);
            path = path.substr(0, path.find('\t'));
        } else if (line.starts_with("@@")) {
            if (path.empty() || !hunk.start(line) ||
                (path == "/dev/null" && hunk.after.remaining != 0))
                return invalid_patch();
        } else if (line.starts_with('+')) {
            return invalid_patch();
        }
    }
    if (hunk.active()) return invalid_patch();
    return findings;
}

} // namespace

common::CommonExpected<std::vector<Finding>> scan(std::string_view patch) noexcept {
    return common::guard_boundary(common::CommonError::Internal, [&] { return scan_patch(patch); });
}

} // namespace aiformat::stub_scan
