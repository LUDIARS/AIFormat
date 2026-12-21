#include "marker.h"

#include <cstddef>
#include <string_view>

namespace aiformat::stub {
namespace {

bool identifier_char(char c) noexcept {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

bool starts_word(std::string_view text, std::string_view word) noexcept {
    return text.starts_with(word) &&
           (text.size() == word.size() || !identifier_char(text[word.size()]));
}

std::string_view skip_spaces(std::string_view text) noexcept {
    const auto start = text.find_first_not_of(" \t");
    return start == std::string_view::npos ? std::string_view{} : text.substr(start);
}

} // namespace

std::string_view first_marker(std::string_view line) noexcept {
    const auto last = line.find_last_not_of(" \t\r");
    if (last == std::string_view::npos) return {};
    line = skip_spaces(line.substr(0, last + 1));
    if (line.ends_with("// stub-scan: ignore") || line.ends_with("# stub-scan: ignore")) return {};

    for (std::size_t i = 0; i < line.size(); ++i) {
        const auto tail = line.substr(i);
        if (tail.starts_with("//") || tail.starts_with("/*") || tail.starts_with('#') ||
            (i == 0 && tail.starts_with('*'))) {
            const auto body = skip_spaces(tail.substr(tail.front() == '/' ? 2 : 1));
            for (const std::string_view word : {"TODO", "FIXME", "STUB"}) {
                if (starts_word(body, word)) return word;
            }
        }
        if (i != 0 && identifier_char(line[i - 1])) continue;
        if (tail.starts_with("todo!")) return "todo!";                   // stub-scan: ignore
        if (tail.starts_with("unimplemented!")) return "unimplemented!"; // stub-scan: ignore
        if (starts_word(tail, "raise NotImplementedError")) {            // stub-scan: ignore
            return "NotImplementedError";
        }
    }
    return {};
}

} // namespace aiformat::stub
