#pragma once

#include "aiformat/common/json.h"
#include "aiformat/leak/category_policy.h"
#include "aiformat/leak/error.h"
#include "aiformat/leak/github_repositories.h"
#include "aiformat/leak/host_identifiers.h"
#include "aiformat/leak/keyword_config.h"
#include "aiformat/leak/scanner.h"
#include "aiformat/leak_cli/console.h"
#include "aiformat/public_leak_audit/options.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// 公開リポジトリのメタデータと、ワークスペースにある checkout の追跡ファイルの監査。
// 移行元: scripts/github-public-leak-audit.mjs の classifyRepositoryFindings /
// repositoryAuditReference / createRepositoryAuditError / scanRepositoryCheckouts / isAuditClean /
// runAudit と、レポートの出力。
//
// 公開でないリポジトリの名前・パス・所見の場所は秘密として扱い、件数だけを数える。
// 登録語の値は、所見・失敗の文言・進み具合の表示のどこにも出さない (id に置き換える)。

namespace aiformat::public_leak_audit {

// 所見が見つかった面。
enum class Surface : std::uint8_t { Metadata, LocalTrackedFiles };

// "metadata" / "local-tracked-files"。
[[nodiscard]] std::string_view to_string(Surface surface) noexcept;

struct AuditFinding {
    std::string repository{}; // 登録語の値を伏せた owner/name
    Surface surface = Surface::Metadata;
    std::string field{}; // Metadata のときだけ: "name" か "description"
    std::string path{}; // LocalTrackedFiles のときだけ: 登録語の値を伏せた相対パス
    std::size_t line = 0; // LocalTrackedFiles のときだけ: 1 始まり
    std::vector<std::string> keyword_ids{};
    std::vector<leak::FindingKind> kinds{}; // 従来の語だけの所見では空
};

// 監査を終えられなかった箇所 (レポートの errors の 1 件)。
struct AuditFailure {
    std::string stage{}; // "local-scan" か "visibility"
    std::string repository{}; // 公開なら値を伏せた owner/name、それ以外はハッシュのラベル
    std::string message{}; // 公開でなければ、詳細を伏せた固定の文言
};

struct ClassifiedFindings {
    std::vector<AuditFinding> public_findings{};
    std::size_t private_findings_ignored = 0;
};

// 公開リポジトリの所見だけを、場所つきで残す。公開でないリポジトリの所見は件数だけにする。
[[nodiscard]] leak::LeakExpected<ClassifiedFindings> classify_repository_findings(
    const leak::Repository& repository, std::span<const leak::Finding> repository_findings,
    std::span<const leak::Keyword> keywords = {}) noexcept;

// レポートや進み具合の表示でリポジトリを指す名前。公開なら値を伏せた owner/name、
// それ以外は名前を出さないハッシュのラベル。
[[nodiscard]] leak::LeakExpected<std::string> repository_audit_reference(
    const leak::Repository& repository, std::span<const leak::Keyword> keywords = {}) noexcept;

// errors の 1 件を作る。message の中の private_paths (checkout の場所) は "[local-path]"
// に置き換える。 公開でないリポジトリでは message を捨て、固定の文言にする。
[[nodiscard]] leak::LeakExpected<AuditFailure> create_repository_audit_error(
    std::string_view stage, const leak::Repository& repository, std::string_view message,
    std::span<const leak::Keyword> keywords = {},
    std::span<const std::string> private_paths = {}) noexcept;

// 追跡ファイルの一覧を読む関数と、それを走査する関数。テストでは偽物に差し替える。
using TrackedFileReader =
    std::function<leak::LeakExpected<std::vector<std::string>>(std::string_view repository_path)>;
using TrackedFileScanner = std::function<leak::LeakExpected<std::vector<leak::Finding>>(
    std::string_view repository_path, std::span<const leak::Keyword> keywords,
    const leak::ScanDirectoryConfig& config)>;
// checkout を読む直前に呼ばれる (進み具合の表示用)。
using CheckoutScanObserver = std::function<void(const leak::Repository& repository)>;

struct CheckoutScanConfig {
    std::vector<std::string> ignore_patterns{};
    std::vector<leak::Detector> detectors{};
    std::optional<leak::ScanExclusions> exclusions{};
    TrackedFileReader read_tracked_files{};  // 空なら leak::list_tracked_files
    TrackedFileScanner scan_tracked_files{}; // 空なら leak::scan_directory
    CheckoutScanObserver on_scan{};          // 空なら何もしない
};

struct CheckoutScanResult {
    std::vector<AuditFinding> public_findings{};
    std::vector<AuditFailure> errors{};
    std::size_t local_public_repositories_scanned = 0;
    std::size_t local_private_repositories_scanned = 0;
    std::size_t private_findings_ignored = 0;
};

// repository を指すローカルの checkout をすべて走査する。読めなかった checkout は errors
// に積み、 読めた checkout の所見は残す (1 つ読めなくても、ほかの所見を隠さない)。
[[nodiscard]] leak::LeakExpected<CheckoutScanResult> scan_repository_checkouts(
    const leak::Repository& repository,
    std::span<const leak::WorkspaceRepository> workspace_repositories,
    std::span<const leak::Keyword> keywords, const CheckoutScanConfig& config = {}) noexcept;

// 所見も、終えられなかった箇所も無いときだけ true。
[[nodiscard]] bool is_audit_clean(std::span<const AuditFinding> findings,
                                  std::span<const AuditFailure> errors) noexcept;

struct AuditMetrics {
    std::size_t local_public_repositories_scanned = 0;
    std::size_t local_private_repositories_scanned = 0;
    std::size_t private_findings_ignored = 0;
    std::size_t public_repositories_missing_locally = 0;
    std::size_t unclassified_local_repositories = 0;
    std::size_t keyword_labels_checked = 0;
    std::vector<std::string> detectors_checked{};
    std::size_t advisory_findings = 0;
    leak::KindCounts findings_by_category{};
    leak::RepositoryKindCounts findings_by_repository{};
};

struct AuditReport {
    std::string script{}; // "github-public-leak-audit" (Node 版のレポートと同じ値)
    // ゲートを落とす所見も、終えられなかった箇所も無いときだけ true。
    bool gate = false;
    std::string scope{};
    std::vector<std::string> organizations{};        // 登録語の値を伏せたもの
    std::vector<std::string> target_organizations{}; // 登録語の値を伏せたもの
    std::vector<AuditFinding> findings{};            // ゲートを落とす所見
    std::vector<AuditFinding> advisory_findings{}; // 扱いが advisory の所見 (ゲートを落とさない)
    std::vector<AuditFailure> errors{};
    std::vector<std::string> public_repositories_missing_locally{}; // 登録語の値を伏せたもの
    AuditMetrics metrics{};
};

// 外部コマンドの差し替え。テストでは gh を偽の実行関数にする。
struct AuditDependencies {
    leak::CommandRunner command_runner{}; // 空なら leak::run_command (git / gh を起動する)
};

// 監査を実行する。options は parse_arguments を通ったもの (organizations と workspace_path
// がある)。 options.verbose のときは、進み具合を console の標準エラーへ書く。
// 一覧を読めない・語が 1 つも無いなど、監査を始められないときは失敗を返す。
[[nodiscard]] leak::LeakExpected<AuditReport> run_audit(const Options& options,
                                                        const AuditDependencies& dependencies,
                                                        const leak_cli::Console& console) noexcept;

// Node 版が JSON.stringify で出していたのと同じキー名・同じ並びの JSON。
// 確保に失敗すると std::bad_alloc を投げる。
[[nodiscard]] common::Json to_json(const AuditFinding& finding);
[[nodiscard]] common::Json to_json(const AuditReport& report);

// 人が読む形のレポート。件数は標準出力、ゲートを落とす所見と終えられなかった箇所は標準エラーへ書く。
void print_human_report(const AuditReport& report, const leak_cli::Console& console);

// 終えられなかった箇所があれば 2、ゲートを落とす所見があれば 1、どちらも無ければ 0。
[[nodiscard]] int audit_exit_code(const AuditReport& report) noexcept;

} // namespace aiformat::public_leak_audit
