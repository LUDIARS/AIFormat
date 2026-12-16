#include "aiformat/public_history_audit/options.h"

#include "aiformat/common/arguments.h"
#include "aiformat/common/boundary.h"
#include "aiformat/leak_cli/paths.h"

#include <utility>
#include <vector>

namespace aiformat::public_history_audit {

namespace {

using common::CommonError;
using common::CommonExpected;
using common::Unexpected;

[[nodiscard]] Unexpected<common::CommonFailure> invalid(std::string message) {
    return common::make_failure(CommonError::InvalidArgument, std::move(message));
}

[[nodiscard]] CommonExpected<std::string> resolved_value(common::ArgumentCursor& cursor,
                                                         std::string_view option) {
    const CommonExpected<std::string> value = cursor.value_for(option);
    if (!value) return Unexpected(value.error());
    CommonExpected<std::string> resolved = leak_cli::resolve_path(*value);
    if (!resolved) return invalid("Cannot resolve the " + std::string(option) + " path.");
    return resolved;
}

[[nodiscard]] CommonExpected<Options> parse_checked(std::span<const std::string> arguments) {
    Options options;
    common::ArgumentCursor cursor(std::vector<std::string>(arguments.begin(), arguments.end()));
    while (!cursor.done()) {
        const std::string argument = cursor.next();
        if (argument == "--org") {
            CommonExpected<std::string> value = cursor.value_for(argument);
            if (!value) return Unexpected(std::move(value).error());
            options.organizations.push_back(std::move(*value));
        } else if (argument == "--workspace" || argument == "--keywords-file" ||
                   argument == "--output") {
            CommonExpected<std::string> path = resolved_value(cursor, argument);
            if (!path) return Unexpected(std::move(path).error());
            if (argument == "--workspace") {
                options.workspace_path = std::move(*path);
            } else if (argument == "--keywords-file") {
                options.keywords_file = std::move(*path);
            } else {
                options.output_path = std::move(*path);
            }
        } else if (argument == "--limit") {
            const CommonExpected<std::string> raw_limit = cursor.value_for(argument);
            if (!raw_limit) return Unexpected(raw_limit.error());
            const CommonExpected<std::uint64_t> limit =
                common::parse_non_negative_integer(*raw_limit);
            if (!limit) return invalid("--limit must be a non-negative integer.");
            options.limit = *limit;
        } else if (argument == "--json") {
            options.json = true;
        } else if (argument == "--verbose") {
            options.verbose = true;
        } else if (argument == "--help" || argument == "-h") {
            options.help = true;
        } else {
            return invalid("Unknown argument: " + argument);
        }
    }
    return options;
}

} // namespace

CommonExpected<Options> parse_arguments(std::span<const std::string> arguments) noexcept {
    return common::guard_boundary(CommonError::Internal, [&] { return parse_checked(arguments); });
}

CommonExpected<void> check_options(const Options& options) noexcept {
    return common::guard_boundary(CommonError::Internal, [&]() -> CommonExpected<void> {
        if (options.organizations.empty()) return invalid("At least one --org is required.");
        if (!options.workspace_path) return invalid("--workspace is required.");
        if (!options.keywords_file) return invalid("--keywords-file is required.");
        if (!leak_cli::path_exists(*options.workspace_path))
            return invalid("The supplied --workspace path does not exist.");
        if (!leak_cli::path_exists(*options.keywords_file))
            return invalid("The supplied --keywords-file path does not exist.");
        return {};
    });
}

} // namespace aiformat::public_history_audit
