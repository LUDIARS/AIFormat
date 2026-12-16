#pragma once

#include "aiformat/leak/error.h"
#include "aiformat/leak/git_history.h"
#include "aiformat/leak/github_repositories.h"
#include "aiformat/leak/keyword_config.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// 公開リポジトリの、公開済みコミットメッセージの監査。
// 移行元: scripts/github-public-history-audit.mjs の auditPublishedHistory / historyAuditExitCode。
// (同じファイルの引数の解釈と main は、アプリ aiformat-public-history-audit の側に置く。)

namespace aiformat::leak {

// checkout のコミットを読む関数。テストでは偽物に差し替える。
using CommitReader = std::function<LeakExpected<std::vector<Commit>>(
    std::string_view repository_path, std::uint64_t limit)>;
// checkout を読む直前に呼ばれる (進み具合の表示用)。
using HistoryScanObserver =
    std::function<void(const Repository& repository, const WorkspaceRepository& checkout)>;

struct HistoryAuditConfig {
    std::uint64_t limit = 0;
    CommitReader read_commits{};   // 空なら list_published_commit_messages
    HistoryScanObserver on_scan{}; // 空なら何もしない
};

struct HistoryFinding {
    std::string repository{}; // 登録語の値を伏せた owner/name
    std::string surface{};    // "published-commit-message"
    std::string commit{};
    std::vector<std::string> keyword_ids{};
};

struct HistoryError {
    std::string stage{};      // "history-scan"
    std::string repository{}; // redacted_repository_label のラベル
    std::string message{};    // 登録語の値を伏せた文言
};

struct HistoryMetrics {
    std::size_t public_repositories_scanned = 0;
    std::size_t checkouts_scanned = 0;
    std::size_t finding_count = 0;
};

struct HistoryReport {
    std::string script{}; // "github-public-history-audit"
    // 所見も、読めなかった checkout も無いときだけ true。
    // 読めなかったリポジトリを通すと「流出なし」と「見ていない」が同じ結果になる。
    bool gate = false;
    std::string scope{};
    std::vector<HistoryFinding> findings{};
    std::vector<HistoryError> errors{};
    HistoryMetrics metrics{};
};

// 公開リポジトリのうち、ワークスペースに checkout があるものの公開済みコミットメッセージを調べる。
// keywords が空なら InvalidArgument (空のまま進めると「流出なし」と区別できない)。
// 同じコミットが複数の checkout から出たときは 1 件に畳む。
[[nodiscard]] LeakExpected<HistoryReport> audit_published_history(
    std::span<const Repository> repositories,
    std::span<const WorkspaceRepository> workspace_repositories, std::span<const Keyword> keywords,
    const HistoryAuditConfig& config = {}) noexcept;

// 読めなかった checkout があれば 2、所見があれば 1、どちらも無ければ 0。
[[nodiscard]] int history_audit_exit_code(const HistoryReport& report) noexcept;

} // namespace aiformat::leak
