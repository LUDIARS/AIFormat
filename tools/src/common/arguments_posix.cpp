#include "aiformat/common/arguments.h"
#include "aiformat/common/boundary.h"

#include <span>
#include <string>
#include <vector>

namespace aiformat::common {

CommonExpected<std::vector<std::string>> main_arguments(int argc, char** argv) noexcept {
    return guard_boundary(CommonError::Internal, [&]() -> CommonExpected<std::vector<std::string>> {
        std::vector<std::string> arguments;
        if (argc <= 1 || argv == nullptr) return arguments;
        // POSIX の argv はバイト列。そのまま UTF-8 として扱う。
        const std::span<char*> raw(argv, static_cast<std::size_t>(argc));
        arguments.reserve(raw.size() - 1);
        for (const char* argument : raw.subspan(1)) {
            if (argument == nullptr) break;
            arguments.emplace_back(argument);
        }
        return arguments;
    });
}

} // namespace aiformat::common
