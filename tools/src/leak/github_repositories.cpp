#include "aiformat/leak/github_repositories.h"

#include "aiformat/common/boundary.h"
#include "aiformat/common/json.h"
#include "aiformat/common/path_utf8.h"
#include "aiformat/common/process.h"
#include "aiformat/common/text.h"
#include "text_match.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <iterator>
#include <system_error>
#include <utility>

namespace aiformat::leak {

namespace {

using common::Json;
using common::Unexpected;

constexpr std::string_view kRepositoryFields =
    "name,nameWithOwner,visibility,url,isArchived,isEmpty,description";
constexpr std::chrono::milliseconds kListTrackedFilesTimeout = std::chrono::seconds{30};
constexpr std::chrono::milliseconds kRemoteUrlTimeout = std::chrono::seconds{10};

[[nodiscard]] Unexpected<LeakFailure> invalid_inventory(std::string_view organization,
                                                        std::string_view detail) {
    std::string message = "Invalid repository inventory for ";
    message.append(organization).append(": ").append(detail);
    return make_failure(LeakError::InvalidRepositoryInventory, std::move(message));
}

// 文字列のメンバを、前後の空白を落として読む。無い・文字列でない・空なら失敗。
[[nodiscard]] LeakExpected<std::string> require_string(const Json& raw, std::string_view field,
                                                       std::string_view organization) {
    const auto member = raw.find(field);
    const std::string_view value = member != raw.end() && member->is_string()
                                       ? common::trim(member->get_ref<const std::string&>())
                                       : std::string_view{};
    if (value.empty())
        return invalid_inventory(organization, std::string(field) + " must be a non-empty string.");
    return std::string(value);
}

[[nodiscard]] bool is_true(const Json& raw, std::string_view field) {
    const auto member = raw.find(field);
    return member != raw.end() && member->is_boolean() && member->get<bool>();
}

[[nodiscard]] LeakExpected<Repository> normalize_repository(const Json& raw,
                                                            std::string_view organization) {
    if (!raw.is_object()) return invalid_inventory(organization, "expected an object.");

    // 検証の順は Node 版と同じ (visibility → name → nameWithOwner → url)。
    LeakExpected<std::string> raw_visibility = require_string(raw, "visibility", organization);
    if (!raw_visibility) return Unexpected(std::move(raw_visibility).error());
    const std::string visibility_name = common::to_lower(*raw_visibility);
    Repository repository;
    if (visibility_name == "public") {
        repository.visibility = Visibility::Public;
    } else if (visibility_name == "private") {
        repository.visibility = Visibility::Private;
    } else if (visibility_name == "internal") {
        repository.visibility = Visibility::Internal;
    } else {
        return invalid_inventory(organization,
                                 "unsupported visibility \"" + visibility_name + "\".");
    }

    const std::array<std::pair<std::string_view, std::string*>, 3> required_fields = {{
        {"name", &repository.name},
        {"nameWithOwner", &repository.name_with_owner},
        {"url", &repository.url},
    }};
    for (const auto& [field, target] : required_fields) {
        LeakExpected<std::string> value = require_string(raw, field, organization);
        if (!value) return Unexpected(std::move(value).error());
        *target = std::move(*value);
    }
    repository.is_archived = is_true(raw, "isArchived");
    repository.is_empty = is_true(raw, "isEmpty");
    const auto description = raw.find("description");
    if (description != raw.end() && description->is_string()) {
        repository.description = description->get_ref<const std::string&>();
    }
    return repository;
}

[[nodiscard]] LeakExpected<std::vector<Repository>> parse_inventory(
    std::string_view standard_output, std::string_view organization) {
    const common::CommonExpected<Json> parsed = common::parse_json(standard_output);
    if (!parsed) return invalid_inventory(organization, "malformed JSON.");
    if (!parsed->is_array()) return invalid_inventory(organization, "expected an array.");
    std::vector<Repository> repositories;
    repositories.reserve(parsed->size());
    for (const Json& raw : *parsed) {
        LeakExpected<Repository> repository = normalize_repository(raw, organization);
        if (!repository) return Unexpected(std::move(repository).error());
        repositories.push_back(std::move(*repository));
    }
    return repositories;
}

[[nodiscard]] LeakExpected<std::string> run_with(const CommandRunner& command_runner,
                                                 std::string_view command,
                                                 std::span<const std::string> arguments,
                                                 const CommandOptions& options) {
    if (command_runner) return command_runner(command, arguments, options);
    return run_command(command, arguments, options);
}

[[nodiscard]] LeakExpected<std::string> run_command_checked(std::string_view command,
                                                            std::span<const std::string> arguments,
                                                            const CommandOptions& options) {
    std::string working_directory = options.working_directory;
    if (working_directory.empty()) {
        std::error_code error;
        const std::filesystem::path current = std::filesystem::current_path(error);
        if (error)
            return make_failure(LeakError::CommandStartFailed,
                                "Cannot start " + std::string(command) + ".");
        working_directory = common::path_to_utf8(current);
    }
    const common::CommonExpected<common::ProcessResult> result = common::run_process(
        command, arguments,
        common::ProcessOptions{.working_directory = std::move(working_directory),
                               .timeout = options.timeout,
                               .max_output_bytes = common::kDefaultMaxProcessOutputBytes});
    const std::string name(command);
    if (!result) {
        const common::CommonFailure& failure = result.error();
        switch (failure.code) {
            case common::CommonError::ProcessTimedOut:
                return make_failure(LeakError::CommandTimedOut,
                                    "Cannot start " + name + ": timed out.");
            case common::CommonError::ProcessTerminated:
            case common::CommonError::ProcessOutputLimitExceeded:
            case common::CommonError::ProcessIoFailed:
                return make_failure(LeakError::CommandFailed, name + " failed: " + failure.message);
            default:
                return make_failure(LeakError::CommandStartFailed,
                                    "Cannot start " + name + ": " + failure.message);
        }
    }
    if (result->exit_code != 0) {
        const std::string standard_error = common::to_well_formed_utf8(result->standard_error);
        const std::string_view detail = common::trim(standard_error);
        return make_failure(LeakError::CommandFailed,
                            name + " failed: " +
                                (detail.empty() ? "exit " + std::to_string(result->exit_code)
                                                : std::string(detail)));
    }
    return common::to_well_formed_utf8(result->standard_output);
}

// Node の path.basename と同じ。Windows (区切りが `\`) では `\` と `/` の両方を区切りとして扱う。
inline constexpr bool kWindowsPaths = std::filesystem::path::preferred_separator != '/';

[[nodiscard]] std::string_view node_basename(std::string_view path) noexcept {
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

// 末尾の ".git" (大文字小文字を区別しない) を、名前が 1 文字以上残るときだけ落とす。
// 元の式の `(X+?)(?:\.git)?$` に当たる。
[[nodiscard]] std::string_view strip_git_suffix(std::string_view name) noexcept {
    constexpr std::string_view kSuffix = ".git";
    if (name.size() > kSuffix.size() &&
        common::equals_ascii_case_insensitive(name.substr(name.size() - kSuffix.size()), kSuffix)) {
        name.remove_suffix(kSuffix.size());
    }
    return name;
}

[[nodiscard]] bool has_line_terminator(std::string_view text) noexcept {
    std::size_t offset = 0;
    while (offset < text.size()) {
        const common::DecodedCodePoint decoded = common::decode_utf8(text, offset);
        if (common::is_js_line_terminator(decoded.code_point)) return true;
        offset += decoded.length;
    }
    return false;
}

// prefix (大文字小文字を区別しない) の後ろを "owner/rest" に分ける。owner は `/` を含まない 1
// 文字以上。
[[nodiscard]] bool split_owner(std::string_view text, std::string_view prefix,
                               std::string_view& owner, std::string_view& rest) noexcept {
    if (text.size() < prefix.size() ||
        !common::equals_ascii_case_insensitive(text.substr(0, prefix.size()), prefix)) {
        return false;
    }
    const std::string_view path = text.substr(prefix.size());
    const std::size_t separator = path.find('/');
    if (separator == std::string_view::npos || separator == 0) return false;
    owner = path.substr(0, separator);
    rest = path.substr(separator + 1);
    return !rest.empty();
}

[[nodiscard]] LeakExpected<std::vector<WorkspaceRepository>> list_workspace_checked(
    std::string_view workspace_path, const CommandRunner& command_runner) {
    const auto read_failed = [] {
        return make_failure(LeakError::WorkspaceReadFailed, "Cannot read the workspace directory.");
    };
    std::error_code error;
    std::filesystem::path workspace =
        std::filesystem::absolute(common::path_from_utf8(workspace_path), error);
    if (error) return read_failed();
    workspace = workspace.lexically_normal();
    // Node の path.resolve は末尾の区切りを落とす。
    if (!workspace.has_filename() && workspace.has_relative_path())
        workspace = workspace.parent_path();

    std::vector<std::filesystem::path> children;
    std::filesystem::directory_iterator iterator(workspace, error);
    const std::filesystem::directory_iterator end;
    while (!error && iterator != end) {
        std::error_code status_error;
        // シンボリックリンクはディレクトリとして数えない (Node の Dirent.isDirectory と同じ)。
        const bool is_directory =
            iterator->symlink_status(status_error).type() == std::filesystem::file_type::directory;
        const std::string name = common::path_to_utf8(iterator->path().filename());
        if (is_directory && !status_error && !name.starts_with('.'))
            children.push_back(iterator->path());
        iterator.increment(error);
    }
    if (error) return read_failed();
    std::ranges::sort(children); // 実行環境によらず同じ順にする

    std::vector<std::filesystem::path> candidates;
    candidates.push_back(workspace);
    std::ranges::move(children, std::back_inserter(candidates));

    std::vector<WorkspaceRepository> repositories;
    const std::vector<std::string> arguments = {"remote", "get-url", "origin"};
    for (const std::filesystem::path& candidate : candidates) {
        std::error_code probe_error;
        if (!std::filesystem::exists(candidate / ".git", probe_error)) continue;
        if (!std::filesystem::is_directory(candidate, probe_error)) continue;
        std::string candidate_path = common::path_to_utf8(candidate);
        const LeakExpected<std::string> remote = run_with(
            command_runner, "git", arguments,
            CommandOptions{.working_directory = candidate_path, .timeout = kRemoteUrlTimeout});
        // origin を読めないローカルのリポジトリは、GitHub
        // の公開状態と突き合わせられないので飛ばす。
        if (!remote) continue;
        std::optional<std::string> name_with_owner = parse_github_repository_name(*remote);
        if (!name_with_owner) continue;
        repositories.push_back(WorkspaceRepository{.name_with_owner = std::move(*name_with_owner),
                                                   .path = std::move(candidate_path)});
    }
    return repositories;
}

} // namespace

std::string_view to_string(Visibility visibility) noexcept {
    switch (visibility) {
        case Visibility::Public: return "public";
        case Visibility::Private: return "private";
        case Visibility::Internal: return "internal";
    }
    return "private";
}

LeakExpected<std::vector<Repository>> parse_repository_inventory(
    std::string_view standard_output, std::string_view organization) noexcept {
    return common::guard_boundary(LeakError::Internal,
                                  [&] { return parse_inventory(standard_output, organization); });
}

LeakExpected<std::string> run_command(std::string_view command,
                                      std::span<const std::string> arguments,
                                      const CommandOptions& options) noexcept {
    return common::guard_boundary(LeakError::Internal,
                                  [&] { return run_command_checked(command, arguments, options); });
}

LeakExpected<std::vector<Repository>> list_organization_repositories(
    std::string_view organization, const CommandRunner& command_runner) noexcept {
    return common::guard_boundary(
        LeakError::Internal, [&]() -> LeakExpected<std::vector<Repository>> {
            const std::string name(common::trim(organization));
            if (name.empty())
                return make_failure(LeakError::InvalidArgument,
                                    "Organization must be a non-empty string.");
            const std::vector<std::string> arguments = {
                "repo", "list", name, "--limit", "1000", "--json", std::string(kRepositoryFields)};
            LeakExpected<std::string> standard_output =
                run_with(command_runner, "gh", arguments, CommandOptions{});
            if (!standard_output) return Unexpected(std::move(standard_output).error());
            return parse_inventory(*standard_output, name);
        });
}

LeakExpected<std::optional<Repository>> view_repository(
    std::string_view name_with_owner, const CommandRunner& command_runner) noexcept {
    return common::guard_boundary(
        LeakError::Internal, [&]() -> LeakExpected<std::optional<Repository>> {
            const std::string name(common::trim(name_with_owner));
            if (name.empty())
                return make_failure(LeakError::InvalidArgument,
                                    "Repository name must be a non-empty string.");
            const std::vector<std::string> arguments = {"repo", "view", name, "--json",
                                                        std::string(kRepositoryFields)};
            LeakExpected<std::string> standard_output =
                run_with(command_runner, "gh", arguments, CommandOptions{});
            if (!standard_output) return Unexpected(std::move(standard_output).error());
            // gh は 1 件をオブジェクトで返す。一覧と同じ検証を通すために配列で包む。
            const std::string_view owner = std::string_view{name}.substr(0, name.find('/'));
            LeakExpected<std::vector<Repository>> repositories =
                parse_inventory("[" + *standard_output + "]", owner);
            if (!repositories) return Unexpected(std::move(repositories).error());
            if (repositories->empty()) return std::optional<Repository>{};
            return std::optional<Repository>{std::move(repositories->front())};
        });
}

LeakExpected<std::string> redacted_repository_label(std::string_view name_with_owner) noexcept {
    return common::guard_boundary(LeakError::Internal, [&]() -> LeakExpected<std::string> {
        LeakExpected<std::string> digest = detail::private_value_digest(name_with_owner);
        if (!digest) return Unexpected(std::move(digest).error());
        return "private-repository:" + *digest;
    });
}

LeakExpected<std::vector<Keyword>> derive_private_repository_keywords(
    std::span<const Repository> repositories) noexcept {
    return common::guard_boundary(LeakError::Internal, [&]() -> LeakExpected<std::vector<Keyword>> {
        std::vector<Keyword> keywords;
        std::vector<std::string> seen; // 小文字にした値。最初に現れた順を保つ
        for (const Repository& repository : repositories) {
            if (repository.visibility == Visibility::Public) continue;
            for (const std::string* value : {&repository.name_with_owner, &repository.name}) {
                std::string key = common::to_lower(*value);
                if (std::ranges::find(seen, key) != seen.end()) continue;
                LeakExpected<std::string> digest = detail::private_value_digest(*value);
                if (!digest) return Unexpected(std::move(digest).error());
                seen.push_back(std::move(key));
                keywords.push_back(Keyword{.id = "private-repo:" + *digest,
                                           .value = *value,
                                           .match = KeywordMatch::Token,
                                           .category = {}});
            }
        }
        return keywords;
    });
}

LeakExpected<std::vector<MetadataFinding>> scan_public_repository_metadata(
    std::span<const Repository> repositories, std::span<const Keyword> keywords) noexcept {
    return common::guard_boundary(
        LeakError::Internal, [&]() -> LeakExpected<std::vector<MetadataFinding>> {
            std::vector<std::string> lowercase_values;
            lowercase_values.reserve(keywords.size());
            for (const Keyword& keyword : keywords)
                lowercase_values.push_back(common::to_lower(keyword.value));

            std::vector<MetadataFinding> findings;
            for (const Repository& repository : repositories) {
                if (repository.visibility != Visibility::Public) continue;
                const std::array<std::pair<std::string_view, const std::string*>, 2> surfaces = {{
                    {"name", &repository.name},
                    {"description", &repository.description},
                }};
                for (const auto& [field, value] : surfaces) {
                    if (value->empty()) continue;
                    const std::string lowercase_value = common::to_lower(*value);
                    std::vector<std::string> keyword_ids;
                    for (std::size_t index = 0; index < keywords.size(); ++index) {
                        if (detail::includes_keyword(lowercase_value, lowercase_values[index],
                                                     keywords[index].match)) {
                            keyword_ids.push_back(keywords[index].id);
                        }
                    }
                    if (keyword_ids.empty()) continue;
                    // 公開リポジトリの名前そのものに登録語が入っていることがある。名前も伏せてから載せる。
                    LeakExpected<std::string> redacted =
                        redact_keyword_values(repository.name_with_owner, keywords);
                    if (!redacted) return Unexpected(std::move(redacted).error());
                    findings.push_back(MetadataFinding{.repository = std::move(*redacted),
                                                       .surface = "metadata",
                                                       .field = std::string(field),
                                                       .keyword_ids = std::move(keyword_ids)});
                }
            }
            return findings;
        });
}

LeakExpected<std::vector<std::string>> list_tracked_files(
    std::string_view repository_path, const CommandRunner& command_runner) noexcept {
    return common::guard_boundary(
        LeakError::Internal, [&]() -> LeakExpected<std::vector<std::string>> {
            const std::vector<std::string> arguments = {"ls-files", "-z"};
            const LeakExpected<std::string> standard_output =
                run_with(command_runner, "git", arguments,
                         CommandOptions{.working_directory = std::string(repository_path),
                                        .timeout = kListTrackedFilesTimeout});
            if (!standard_output) return Unexpected(standard_output.error());
            std::vector<std::string> files;
            std::size_t begin = 0;
            while (begin < standard_output->size()) {
                std::size_t end = standard_output->find('\0', begin);
                if (end == std::string::npos) end = standard_output->size();
                if (end > begin) files.push_back(standard_output->substr(begin, end - begin));
                begin = end + 1;
            }
            return files;
        });
}

// 元の式:
//   https: /^https:\/\/github\.com\/([^/]+)\/([^/]+?)(?:\.git)?$/i
//   ssh:   /^git@github\.com:([^/]+)\/(.+?)(?:\.git)?$/i
std::optional<std::string> parse_github_repository_name(std::string_view remote) {
    const std::string_view trimmed = common::trim(remote);
    std::string_view owner;
    std::string_view rest;
    if (split_owner(trimmed, "https://github.com/", owner, rest)) {
        // https の名前は `/` を含まない。
        if (rest.find('/') != std::string_view::npos) return std::nullopt;
    } else if (split_owner(trimmed, "git@github.com:", owner, rest)) {
        // ssh の名前は `/` を含んでよいが、`.` は行終端に一致しない。
        if (has_line_terminator(rest)) return std::nullopt;
    } else {
        return std::nullopt;
    }
    std::string name_with_owner(owner);
    name_with_owner.append("/").append(strip_git_suffix(rest));
    return name_with_owner;
}

LeakExpected<std::vector<WorkspaceRepository>> list_workspace_repositories(
    std::string_view workspace_path, const CommandRunner& command_runner) noexcept {
    return common::guard_boundary(LeakError::Internal, [&] {
        return list_workspace_checked(workspace_path, command_runner);
    });
}

std::vector<WorkspaceRepository> select_workspace_repositories(
    const Repository& repository, std::span<const WorkspaceRepository> workspace_repositories) {
    const std::string lowercase_name_with_owner = common::to_lower(repository.name_with_owner);
    const std::string lowercase_name = common::to_lower(repository.name);
    std::vector<WorkspaceRepository> exact;
    std::vector<WorkspaceRepository> aliases;
    for (const WorkspaceRepository& candidate : workspace_repositories) {
        if (common::to_lower(candidate.name_with_owner) != lowercase_name_with_owner) continue;
        const bool same_directory_name =
            common::to_lower(node_basename(candidate.path)) == lowercase_name;
        (same_directory_name ? exact : aliases).push_back(candidate);
    }
    const auto by_path = [](const WorkspaceRepository& left, const WorkspaceRepository& right) {
        return common::locale_compare(left.path, right.path) < 0;
    };
    std::ranges::stable_sort(exact, by_path);
    std::ranges::stable_sort(aliases, by_path);
    std::ranges::move(aliases, std::back_inserter(exact));
    return exact;
}

} // namespace aiformat::leak
