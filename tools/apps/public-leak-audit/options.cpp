#include "aiformat/public_leak_audit/options.h"

#include "aiformat/common/boundary.h"
#include "aiformat/common/text.h"
#include "aiformat/leak_cli/paths.h"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace aiformat::public_leak_audit {

namespace {

using common::CommonError;
using common::CommonExpected;
using common::Unexpected;

[[nodiscard]] Unexpected<common::CommonFailure> invalid(std::string message) {
    return common::make_failure(CommonError::InvalidArgument, std::move(message));
}

// 値を取る引数の値。無い・空・`--` で始まるものは値として受け付けない (Node 版と同じ)。
[[nodiscard]] const std::string* option_value(std::span<const std::string> arguments,
                                              std::size_t index) noexcept {
    if (index + 1 >= arguments.size()) return nullptr;
    const std::string& value = arguments[index + 1];
    return value.empty() || value.starts_with("--") ? nullptr : &value;
}

[[nodiscard]] CommonExpected<std::string> resolved_path(const std::string* value,
                                                        std::string_view option) {
    if (value == nullptr) return invalid(std::string(option) + " requires a path.");
    CommonExpected<std::string> resolved = leak_cli::resolve_path(*value);
    if (!resolved) return invalid("Cannot resolve the " + std::string(option) + " path.");
    return resolved;
}

// 最初に現れた順のまま、同じ文字列の重複を除く ([...new Set(values)] に当たる)。
void remove_duplicates(std::vector<std::string>& values) {
    std::vector<std::string> unique;
    for (std::string& value : values) {
        if (std::ranges::find(unique, value) == unique.end()) unique.push_back(std::move(value));
    }
    values = std::move(unique);
}

[[nodiscard]] CommonExpected<void> check_options(Options& options) {
    remove_duplicates(options.organizations);
    remove_duplicates(options.target_organizations);
    if (!options.help && options.organizations.empty())
        return invalid("At least one --org is required.");
    if (!options.help && !options.workspace_path) {
        return invalid("--workspace is required; repositories are never cloned or downloaded.");
    }
    if (options.target_organizations.empty()) options.target_organizations = options.organizations;

    std::vector<std::string> inventory_organizations;
    for (const std::string& organization : options.organizations)
        inventory_organizations.push_back(common::to_lower(organization));
    for (const std::string& organization : options.target_organizations) {
        if (std::ranges::find(inventory_organizations, common::to_lower(organization)) ==
            inventory_organizations.end()) {
            return invalid("--target-org must also be supplied with --org: " + organization);
        }
    }
    if (options.keywords_file && !leak_cli::path_exists(*options.keywords_file))
        return invalid("The supplied --keywords-file path does not exist.");
    if (options.workspace_path && !leak_cli::path_exists(*options.workspace_path))
        return invalid("The supplied --workspace path does not exist.");
    return {};
}

[[nodiscard]] CommonExpected<Options> parse_checked(std::span<const std::string> arguments) {
    Options options;
    for (std::size_t index = 0; index < arguments.size(); ++index) {
        const std::string& argument = arguments[index];
        if (argument == "--org" || argument == "--target-org") {
            const std::string* organization = option_value(arguments, index);
            if (organization == nullptr)
                return invalid(argument + " requires an organization name.");
            (argument == "--org" ? options.organizations : options.target_organizations)
                .push_back(*organization);
            ++index;
        } else if (argument == "--keywords-file" || argument == "--output" ||
                   argument == "--workspace") {
            CommonExpected<std::string> path =
                resolved_path(option_value(arguments, index), argument);
            if (!path) return Unexpected(std::move(path).error());
            if (argument == "--keywords-file") {
                options.keywords_file = std::move(*path);
            } else if (argument == "--output") {
                options.output_path = std::move(*path);
            } else {
                options.workspace_path = std::move(*path);
            }
            ++index;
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
    const CommonExpected<void> checked = check_options(options);
    if (!checked) return Unexpected(checked.error());
    return options;
}

} // namespace

CommonExpected<Options> parse_arguments(std::span<const std::string> arguments) noexcept {
    return common::guard_boundary(CommonError::Internal, [&] { return parse_checked(arguments); });
}

} // namespace aiformat::public_leak_audit
