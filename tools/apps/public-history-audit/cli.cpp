#include "aiformat/public_history_audit/cli.h"

#include "aiformat/common/atomic_write_file.h"
#include "aiformat/common/boundary.h"
#include "aiformat/common/json.h"
#include "aiformat/common/path_utf8.h"
#include "aiformat/leak/git_history.h"
#include "aiformat/leak/history_audit.h"
#include "aiformat/leak/keyword_config.h"
#include "aiformat/leak/report_json.h"
#include "aiformat/public_history_audit/options.h"

#include <cstdint>
#include <iterator>
#include <string_view>
#include <utility>
#include <vector>

namespace aiformat::public_history_audit {

namespace {

using common::CommonError;
using common::CommonExpected;
using common::Unexpected;
using leak::LeakExpected;
using leak_cli::Console;

// 失敗の文言 (標準エラーに "Error: <文言>" と使い方を出す)。登録語の値を入れない。
[[nodiscard]] Unexpected<common::CommonFailure> fail(std::string message) {
    return common::make_failure(CommonError::InvalidArgument, std::move(message));
}

[[nodiscard]] CommonExpected<leak::HistoryReport> audit(const Options& options,
                                                        const Dependencies& dependencies,
                                                        const Console& console) {
    // 読む順は Node 版と同じ (語ファイル → ワークスペース → GitHub の一覧)。
    const LeakExpected<leak::KeywordConfig> config =
        leak::load_keyword_config(*options.keywords_file);
    if (!config) return fail(config.error().message);
    const LeakExpected<std::vector<leak::WorkspaceRepository>> workspace_repositories =
        leak::list_workspace_repositories(*options.workspace_path, dependencies.command_runner);
    if (!workspace_repositories) return fail(workspace_repositories.error().message);

    std::vector<leak::Repository> repositories;
    for (const std::string& organization : options.organizations) {
        LeakExpected<std::vector<leak::Repository>> listed =
            leak::list_organization_repositories(organization, dependencies.command_runner);
        if (!listed) return fail(listed.error().message);
        std::ranges::move(*listed, std::back_inserter(repositories));
    }

    const leak::HistoryAuditConfig audit_config{
        .limit = options.limit,
        .read_commits =
            [&](std::string_view repository_path, std::uint64_t limit) {
                return leak::list_published_commit_messages(
                    repository_path,
                    leak::PublishedCommitsConfig{.command_runner = dependencies.command_runner,
                                                 .remote = "origin",
                                                 .limit = limit});
            },
        .on_scan =
            [&](const leak::Repository& repository, const leak::WorkspaceRepository&) {
                if (!options.verbose) return;
                // 進み具合の表示でも、リポジトリは名前ではなくハッシュのラベルで指す。
                const LeakExpected<std::string> label =
                    leak::redacted_repository_label(repository.name_with_owner);
                if (label) console.print_error("[history] " + *label);
            },
    };
    LeakExpected<leak::HistoryReport> report = leak::audit_published_history(
        repositories, *workspace_repositories, config->keywords, audit_config);
    if (!report) return fail(report.error().message);
    return std::move(*report);
}

[[nodiscard]] CommonExpected<int> run_checked(std::span<const std::string> arguments,
                                              const Dependencies& dependencies,
                                              const Console& console) {
    const CommonExpected<Options> options = parse_arguments(arguments);
    if (!options) return Unexpected(options.error());
    if (options->help) {
        console.print(kUsage);
        return kExitClean;
    }
    const CommonExpected<void> checked = check_options(*options);
    if (!checked) return Unexpected(checked.error());

    const CommonExpected<leak::HistoryReport> report = audit(*options, dependencies, console);
    if (!report) return Unexpected(report.error());

    const CommonExpected<std::string> serialized = common::serialize_json(leak::to_json(*report));
    if (!serialized) return fail("Cannot serialize the report.");
    if (options->output_path) {
        const CommonExpected<void> written = common::atomic_write_file(
            common::path_from_utf8(*options->output_path), *serialized + "\n");
        if (!written) return fail("Cannot write the report file.");
    }
    if (options->json || !options->output_path) {
        console.print(*serialized);
    } else {
        console.print("history audit: " + std::to_string(report->metrics.finding_count) +
                      " finding(s) across " +
                      std::to_string(report->metrics.public_repositories_scanned) +
                      " public repositories (" + std::to_string(report->metrics.checkouts_scanned) +
                      " checkouts).");
    }
    return leak::history_audit_exit_code(*report);
}

} // namespace

int run(std::span<const std::string> arguments, const Dependencies& dependencies,
        const Console& console) noexcept {
    const CommonExpected<int> exit_code = common::guard_boundary(
        CommonError::Internal, [&] { return run_checked(arguments, dependencies, console); });
    if (exit_code) return *exit_code;
    // Node 版と同じく、失敗の文言の後ろに使い方を出す。出すこと自体に失敗しても 2 を返す。
    static_cast<void>(common::guard_boundary(CommonError::Internal, [&]() -> CommonExpected<void> {
        console.print_error("Error: " + exit_code.error().message + "\n\n" + std::string(kUsage));
        return {};
    }));
    return kExitFailure;
}

} // namespace aiformat::public_history_audit
