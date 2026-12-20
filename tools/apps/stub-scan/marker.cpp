#include "marker.h"

#include "aiformat/common/text.h"

#include <cstddef>
#include <string_view>

namespace aiformat::stub_scan {
namespace {

[[nodiscard]] bool word_end(std::string_view text, std::size_t offset) noexcept {
    if (offset == text.size()) return true;
    const char c = text[offset];
    return !(('a' <= c && c <= 'z') || ('A' <= c && c <= 'Z') || ('0' <= c && c <= '9') ||
             c == '_');
}

[[nodiscard]] std::string_view comment_kind(std::string_view body) noexcept {
    const auto start = body.find_first_not_of(" \t");
    if (start == std::string_view::npos) return {};
    body.remove_prefix(start);
    for (const std::string_view kind : {"TODO", "FIXME", "STUB"}) {
        if (common::equals_ascii_case_insensitive(body.substr(0, kind.size()), kind) &&
            word_end(body, kind.size()))
            return kind;
    }
    return {};
}

} // namespace

std::string_view marker(std::string_view line) noexcept {
    line = common::trim(line);
    if (line.ends_with("[stub-scan:allow]")) return {};
    // テスト入力などの引用内を飛ばす。行をまたいで引用状態を持ち越さない。
    char quote = '\0';
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (quote != '\0') {
            if (c == '\\' && i + 1 < line.size())
                ++i;
            else if (c == quote)
                quote = '\0';
            continue;
        }
        if (c == '"' || c == '\'' || c == '`') {
            quote = c;
            continue;
        }
        auto body = line.substr(i);
        if (body.starts_with("//") || body.starts_with("/*"))
            body.remove_prefix(2);
        else if (body.starts_with('#') || (i == 0 && body.starts_with('*')))
            body.remove_prefix(1);
        else
            continue;
        const auto kind = comment_kind(body);
        if (!kind.empty()) return kind;
    }
    for (const std::string_view prefix :
         {"raise NotImplementedError", "throw new NotImplementedException"}) {
        if (line.starts_with(prefix) && word_end(line, prefix.size())) return "STUB";
    }
    if (line.starts_with("unimplemented!(") || line.starts_with("todo!(")) return "STUB";
    return {};
}

} // namespace aiformat::stub_scan
