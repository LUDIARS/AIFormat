#include "aiformat/public_leak_audit/cli.h"

#include "aiformat/common/atomic_write_file.h"
#include "aiformat/common/boundary.h"
#include "aiformat/common/json.h"
#include "aiformat/common/path_utf8.h"
#include "aiformat/public_leak_audit/options.h"

#include <string_view>
#include <utility>

namespace aiformat::public_leak_audit {

namespace {

using common::CommonError;
using common::CommonExpected;
using common::Unexpected;
using leak_cli::Console;

constexpr std::string_view kProgramName = "aiformat-public-leak-audit";

// 失敗の文言 (標準エラーに "aiformat-public-leak-audit: <文言>" として出す)。
[[nodiscard]] Unexpected<common::CommonFailure> fail(std::string message) {
    return common::make_failure(CommonError::InvalidArgument, std::move(message));
}

[[nodiscard]] CommonExpected<int> run_checked(std::span<const std::string> arguments,
                                              const AuditDependencies& dependencies,
                                              const Console& console) {
    const CommonExpected<Options> options = parse_arguments(arguments);
    if (!options) return Unexpected(options.error());
    if (options->help) {
        console.print(kUsage);
        return kExitClean;
    }

    const leak::LeakExpected<AuditReport> report = run_audit(*options, dependencies, console);
    if (!report) return fail(report.error().message);
    const CommonExpected<std::string> serialized = common::serialize_json(to_json(*report));
    if (!serialized) return fail("Cannot serialize the report.");
    if (options->output_path) {
        const CommonExpected<void> written = common::atomic_write_file(
            common::path_from_utf8(*options->output_path), *serialized + "\n");
        if (!written) return fail("Cannot write the report file.");
    }
    if (options->json) {
        console.print(*serialized);
    } else {
        print_human_report(*report, console);
    }
    return audit_exit_code(*report);
}

} // namespace

int run(std::span<const std::string> arguments, const AuditDependencies& dependencies,
        const Console& console) noexcept {
    const CommonExpected<int> exit_code = common::guard_boundary(
        CommonError::Internal, [&] { return run_checked(arguments, dependencies, console); });
    if (exit_code) return *exit_code;
    // 失敗の文言を出す。出すこと自体に失敗しても、終了コードは失敗のまま返す。
    static_cast<void>(common::guard_boundary(CommonError::Internal, [&]() -> CommonExpected<void> {
        console.print_error(std::string(kProgramName) + ": " + exit_code.error().message);
        return {};
    }));
    return kExitFailure;
}

} // namespace aiformat::public_leak_audit
