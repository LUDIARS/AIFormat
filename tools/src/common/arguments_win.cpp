#include "aiformat/common/arguments.h"
#include "aiformat/common/boundary.h"
#include "unique_handle.h"
#include "wide_string.h"

#include <windows.h>

// shellapi.h は windows.h の後でしか読めないので、上の include と同じ塊にしない
// (整形が名前順に並べ替える)。
#include <shellapi.h>

#include <span>
#include <string>
#include <vector>

namespace aiformat::common {

namespace {

struct LocalArgumentsTraits {
    using Handle = LPWSTR*;
    static Handle invalid() noexcept { return nullptr; }
    static void close(Handle handle) noexcept { static_cast<void>(LocalFree(handle)); }
};

} // namespace

CommonExpected<std::vector<std::string>> main_arguments(int /*argc*/, char** /*argv*/) noexcept {
    return guard_boundary(CommonError::Internal, [&]() -> CommonExpected<std::vector<std::string>> {
        // argv は ANSI コードページに変換済みで、表せない文字が失われている。UTF-16
        // のコマンドラインから作り直す。
        int count = 0;
        const detail::UniqueHandle<LocalArgumentsTraits> wide_arguments(
            CommandLineToArgvW(GetCommandLineW(), &count));
        if (!wide_arguments.valid() || count < 0) {
            return make_failure(CommonError::InvalidArgument, "Cannot read the command line.");
        }
        std::vector<std::string> arguments;
        const std::span<LPWSTR> raw(wide_arguments.get(), static_cast<std::size_t>(count));
        if (raw.size() <= 1) return arguments;
        arguments.reserve(raw.size() - 1);
        for (const wchar_t* argument : raw.subspan(1))
            arguments.push_back(detail::narrow_utf8(argument));
        return arguments;
    });
}

} // namespace aiformat::common
