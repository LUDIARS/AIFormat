#include "aiformat/leak/history_audit.h"

#include "aiformat/common/boundary.h"

#include <set>
#include <utility>

namespace aiformat::leak {

namespace {

using common::Unexpected;

[[nodiscard]] LeakExpected<std::vector<Commit>> read_commits(const HistoryAuditConfig& config,
                                                             std::string_view path) {
    if (config.read_commits) return config.read_commits(path, config.limit);
    return list_published_commit_messages(
        path,
        PublishedCommitsConfig{.command_runner = {}, .remote = "origin", .limit = config.limit});
}

// 1 つの checkout を読んで所見を足す。読めなかったときは失敗を返す (呼び出し側が errors に積む)。
[[nodiscard]] LeakExpected<void> scan_checkout(const Repository& repository,
                                               const WorkspaceRepository& checkout,
                                               std::span<const Keyword> keywords,
                                               const HistoryAuditConfig& config,
                                               HistoryReport& report) {
    const LeakExpected<std::vector<Commit>> commits = read_commits(config, checkout.path);
    if (!commits) return Unexpected(commits.error());
    ++report.metrics.checkouts_scanned;
    LeakExpected<std::vector<CommitFinding>> commit_findings =
        scan_commit_messages(*commits, keywords);
    if (!commit_findings) return Unexpected(std::move(commit_findings).error());
    for (CommitFinding& finding : *commit_findings) {
        LeakExpected<std::string> redacted =
            redact_keyword_values(repository.name_with_owner, keywords);
        if (!redacted) return Unexpected(std::move(redacted).error());
        report.findings.push_back(HistoryFinding{.repository = std::move(*redacted),
                                                 .surface = "published-commit-message",
                                                 .commit = std::move(finding.commit),
                                                 .keyword_ids = std::move(finding.keyword_ids)});
    }
    return {};
}

// 同じコミットが複数の checkout から出るので畳む。公開面としては 1 件。
void fold_duplicate_findings(std::vector<HistoryFinding>& findings) {
    std::set<std::pair<std::string, std::string>> seen;
    std::vector<HistoryFinding> unique;
    unique.reserve(findings.size());
    for (HistoryFinding& finding : findings) {
        if (!seen.emplace(finding.repository, finding.commit).second) continue;
        unique.push_back(std::move(finding));
    }
    findings = std::move(unique);
}

[[nodiscard]] LeakExpected<HistoryReport> audit_checked(
    std::span<const Repository> repositories,
    std::span<const WorkspaceRepository> workspace_repositories, std::span<const Keyword> keywords,
    const HistoryAuditConfig& config) {
    LeakExpected<std::vector<Keyword>> normalized = normalize_keywords(keywords);
    if (!normalized) return Unexpected(std::move(normalized).error());
    if (normalized->empty()) {
        return make_failure(LeakError::InvalidArgument,
                            "At least one keyword is required for a history audit.");
    }

    HistoryReport report;
    report.script = "github-public-history-audit";
    report.scope = "commit messages reachable from remote refs of local public repositories";
    for (const Repository& repository : repositories) {
        if (repository.visibility != Visibility::Public) continue;
        const std::vector<WorkspaceRepository> checkouts =
            select_workspace_repositories(repository, workspace_repositories);
        if (checkouts.empty()) continue;
        ++report.metrics.public_repositories_scanned;
        for (const WorkspaceRepository& checkout : checkouts) {
            if (config.on_scan) config.on_scan(repository, checkout);
            const LeakExpected<void> scanned =
                scan_checkout(repository, checkout, *normalized, config, report);
            if (scanned) continue;
            // 失敗の文言 (git の stderr など) は登録語の値を含み得る。値を伏せてから載せる。
            // リポジトリは名前ではなくハッシュのラベルで指す。
            LeakExpected<std::string> label = redacted_repository_label(repository.name_with_owner);
            if (!label) return Unexpected(std::move(label).error());
            LeakExpected<std::string> message =
                redact_keyword_values(scanned.error().message, *normalized);
            if (!message) return Unexpected(std::move(message).error());
            report.errors.push_back(HistoryError{.stage = "history-scan",
                                                 .repository = std::move(*label),
                                                 .message = std::move(*message)});
        }
    }

    fold_duplicate_findings(report.findings);
    report.metrics.finding_count = report.findings.size();
    report.gate = report.findings.empty() && report.errors.empty();
    return report;
}

} // namespace

LeakExpected<HistoryReport> audit_published_history(
    std::span<const Repository> repositories,
    std::span<const WorkspaceRepository> workspace_repositories, std::span<const Keyword> keywords,
    const HistoryAuditConfig& config) noexcept {
    return common::guard_boundary(LeakError::Internal, [&] {
        return audit_checked(repositories, workspace_repositories, keywords, config);
    });
}

int history_audit_exit_code(const HistoryReport& report) noexcept {
    if (!report.errors.empty()) return 2;
    if (!report.findings.empty()) return 1;
    return 0;
}

} // namespace aiformat::leak
