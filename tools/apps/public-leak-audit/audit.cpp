#include "aiformat/public_leak_audit/audit.h"

#include "aiformat/common/boundary.h"
#include "aiformat/common/text.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <utility>

namespace aiformat::public_leak_audit {

namespace {

using common::Unexpected;
using leak::Keyword;
using leak::LeakError;
using leak::LeakExpected;
using leak::Repository;
using leak::Visibility;
using leak::WorkspaceRepository;
using leak_cli::Console;

constexpr std::string_view kSuppressedMessage =
    "Repository details suppressed because visibility is not confirmed public.";
constexpr std::string_view kLocalPathPlaceholder = "[local-path]";

[[nodiscard]] bool is_public(const Repository& repository) noexcept {
    return repository.visibility == Visibility::Public;
}

// "owner/name" の owner (最初の `/` より前)。
[[nodiscard]] std::string_view owner_of(std::string_view name_with_owner) noexcept {
    return name_with_owner.substr(0, name_with_owner.find('/'));
}

[[nodiscard]] bool contains(std::span<const std::string> values, std::string_view value) {
    return std::ranges::find(values, value) != values.end();
}

void replace_all(std::string& text, std::string_view from, std::string_view to) {
    if (from.empty()) return;
    std::size_t position = text.find(from);
    while (position != std::string::npos) {
        text.replace(position, from.size(), to);
        position = text.find(from, position + to.size());
    }
}

[[nodiscard]] std::string replaced_character(std::string_view text, char from, char to) {
    std::string result(text);
    std::ranges::replace(result, from, to);
    return result;
}

[[nodiscard]] LeakExpected<ClassifiedFindings> classify_checked(
    const Repository& repository, std::span<const leak::Finding> repository_findings,
    std::span<const Keyword> keywords) {
    ClassifiedFindings classified;
    if (!is_public(repository)) {
        classified.private_findings_ignored = repository_findings.size();
        return classified;
    }
    classified.public_findings.reserve(repository_findings.size());
    for (const leak::Finding& finding : repository_findings) {
        LeakExpected<std::string> name =
            leak::redact_keyword_values(repository.name_with_owner, keywords);
        if (!name) return Unexpected(std::move(name).error());
        LeakExpected<std::string> path = leak::redact_keyword_values(finding.file, keywords);
        if (!path) return Unexpected(std::move(path).error());
        classified.public_findings.push_back(AuditFinding{.repository = std::move(*name),
                                                          .surface = Surface::LocalTrackedFiles,
                                                          .field = {},
                                                          .path = std::move(*path),
                                                          .line = finding.line,
                                                          .keyword_ids = finding.keyword_ids,
                                                          .kinds = finding.kinds});
    }
    return classified;
}

[[nodiscard]] LeakExpected<std::string> reference_checked(const Repository& repository,
                                                          std::span<const Keyword> keywords) {
    return is_public(repository) ? leak::redact_keyword_values(repository.name_with_owner, keywords)
                                 : leak::redacted_repository_label(repository.name_with_owner);
}

[[nodiscard]] LeakExpected<AuditFailure> audit_error_checked(
    std::string_view stage, const Repository& repository, std::string_view message,
    std::span<const Keyword> keywords, std::span<const std::string> private_paths) {
    LeakExpected<std::string> reference = reference_checked(repository, keywords);
    if (!reference) return Unexpected(std::move(reference).error());
    AuditFailure failure{.stage = std::string(stage),
                         .repository = std::move(*reference),
                         .message = std::string(kSuppressedMessage)};
    if (!is_public(repository)) return failure;

    std::string detail(message);
    for (const std::string& private_path : private_paths) {
        if (private_path.empty()) continue;
        // 区切りが `\` でも `/` でも置き換える (git の出力はどちらの形でも書く)。
        replace_all(detail, private_path, kLocalPathPlaceholder);
        replace_all(detail, replaced_character(private_path, '\\', '/'), kLocalPathPlaceholder);
        replace_all(detail, replaced_character(private_path, '/', '\\'), kLocalPathPlaceholder);
    }
    LeakExpected<std::string> redacted = leak::redact_keyword_values(detail, keywords);
    if (!redacted) return Unexpected(std::move(redacted).error());
    failure.message = std::move(*redacted);
    return failure;
}

// 1 つの checkout を走査して result に足す。読めなかったときは失敗を返す (呼び出し側が errors
// に積む)。
[[nodiscard]] LeakExpected<void> scan_checkout(const Repository& repository,
                                               const WorkspaceRepository& checkout,
                                               std::span<const Keyword> keywords,
                                               const CheckoutScanConfig& config,
                                               CheckoutScanResult& result) {
    LeakExpected<std::vector<std::string>> tracked_files =
        config.read_tracked_files ? config.read_tracked_files(checkout.path)
                                  : leak::list_tracked_files(checkout.path);
    if (!tracked_files) return Unexpected(std::move(tracked_files).error());
    const leak::ScanDirectoryConfig scan_config{.ignore_patterns = config.ignore_patterns,
                                                .include_content = false,
                                                .ignore_nested_repositories = false,
                                                .relative_files = std::move(*tracked_files),
                                                .strict = true,
                                                .detectors = config.detectors,
                                                .exclusions = config.exclusions};
    const LeakExpected<std::vector<leak::Finding>> repository_findings =
        config.scan_tracked_files ? config.scan_tracked_files(checkout.path, keywords, scan_config)
                                  : leak::scan_directory(checkout.path, keywords, scan_config);
    if (!repository_findings) return Unexpected(repository_findings.error());
    LeakExpected<ClassifiedFindings> classified =
        classify_checked(repository, *repository_findings, keywords);
    if (!classified) return Unexpected(std::move(classified).error());
    if (is_public(repository)) {
        std::ranges::move(classified->public_findings, std::back_inserter(result.public_findings));
        ++result.local_public_repositories_scanned;
    } else {
        result.private_findings_ignored += classified->private_findings_ignored;
        ++result.local_private_repositories_scanned;
    }
    return {};
}

[[nodiscard]] LeakExpected<CheckoutScanResult> scan_checkouts_checked(
    const Repository& repository, std::span<const WorkspaceRepository> workspace_repositories,
    std::span<const Keyword> keywords, const CheckoutScanConfig& config) {
    CheckoutScanResult result;
    for (const WorkspaceRepository& checkout :
         leak::select_workspace_repositories(repository, workspace_repositories)) {
        if (config.on_scan) config.on_scan(repository);
        const LeakExpected<void> scanned =
            scan_checkout(repository, checkout, keywords, config, result);
        if (scanned) continue;
        const std::array<std::string, 1> private_paths = {checkout.path};
        LeakExpected<AuditFailure> failure = audit_error_checked(
            "local-scan", repository, scanned.error().message, keywords, private_paths);
        if (!failure) return Unexpected(std::move(failure).error());
        result.errors.push_back(std::move(*failure));
    }
    return result;
}

// 語の値 (小文字にしたもの) が同じ語を 1 つにまとめる。先に書かれた語 (語ファイルの語) を残す。
[[nodiscard]] LeakExpected<std::vector<Keyword>> merge_keywords(std::vector<Keyword> local,
                                                                std::vector<Keyword> derived) {
    std::ranges::move(derived, std::back_inserter(local));
    LeakExpected<std::vector<Keyword>> normalized = leak::normalize_keywords(local);
    if (!normalized) return Unexpected(std::move(normalized).error());

    std::vector<Keyword> merged;
    std::vector<std::string> value_keys;
    std::vector<std::string> ids;
    for (Keyword& keyword : *normalized) {
        std::string value_key = common::to_lower(keyword.value);
        if (contains(value_keys, value_key)) continue;
        std::string id = keyword.id;
        for (std::size_t suffix = 2; contains(ids, id); ++suffix)
            id = keyword.id + ":" + std::to_string(suffix);
        ids.push_back(id);
        value_keys.push_back(std::move(value_key));
        keyword.id = std::move(id);
        merged.push_back(std::move(keyword));
    }
    return merged;
}

// 一覧の中の同じリポジトリ (名前を小文字にして比べる) を 1 つにする。最初に現れた位置に、
// 後から現れた内容を置く (Map に同じ鍵で入れ直すのと同じ)。
[[nodiscard]] std::vector<Repository> unique_repositories(std::vector<Repository> inventories) {
    std::vector<Repository> repositories;
    std::vector<std::string> keys;
    for (Repository& repository : inventories) {
        std::string key = common::to_lower(repository.name_with_owner);
        const auto existing = std::ranges::find(keys, key);
        if (existing == keys.end()) {
            keys.push_back(std::move(key));
            repositories.push_back(std::move(repository));
        } else {
            repositories[static_cast<std::size_t>(std::distance(keys.begin(), existing))] =
                std::move(repository);
        }
    }
    return repositories;
}

[[nodiscard]] std::vector<std::string> lowercase_all(std::span<const std::string> values) {
    std::vector<std::string> lowered;
    lowered.reserve(values.size());
    for (const std::string& value : values) lowered.push_back(common::to_lower(value));
    return lowered;
}

[[nodiscard]] LeakExpected<std::vector<std::string>> redact_all(std::span<const std::string> values,
                                                                std::span<const Keyword> keywords) {
    std::vector<std::string> redacted;
    redacted.reserve(values.size());
    for (const std::string& value : values) {
        LeakExpected<std::string> text = leak::redact_keyword_values(value, keywords);
        if (!text) return Unexpected(std::move(text).error());
        redacted.push_back(std::move(*text));
    }
    return redacted;
}

[[nodiscard]] Repository unconfirmed_repository(std::string_view name_with_owner) {
    // 公開と確かめられていないリポジトリ。名前を出さない側 (Private) として扱う。
    Repository repository;
    repository.name_with_owner = std::string(name_with_owner);
    repository.visibility = Visibility::Private;
    return repository;
}

// 監査の途中の状態。run_audit の各段がここに足していく。
struct AuditState {
    std::vector<Repository> repositories{};     // 重複を除いた一覧 (全 organization)
    std::vector<std::string> inventory_names{}; // repositories の名前を小文字にしたもの
    std::vector<std::string> target_organizations{}; // 小文字にしたもの
    std::vector<Repository> target_repositories{};   // 名前の順
    std::vector<Repository> public_repositories{};   // target のうち公開のもの
    leak::KeywordConfig local_config{};
    std::vector<Keyword> keywords{};
    std::vector<leak::Detector> detectors{};
    leak::ScanExclusions exclusions{};
    std::vector<WorkspaceRepository> workspace_repositories{};
    std::vector<AuditFinding> findings{}; // ゲート側と advisory を分ける前の全所見
    std::vector<AuditFailure> errors{};
    AuditMetrics metrics{};
};

[[nodiscard]] bool is_target(const AuditState& state, std::string_view name_with_owner) {
    return contains(state.target_organizations, common::to_lower(owner_of(name_with_owner)));
}

[[nodiscard]] bool in_inventory(const AuditState& state, std::string_view name_with_owner) {
    return contains(state.inventory_names, common::to_lower(name_with_owner));
}

[[nodiscard]] LeakExpected<void> read_inventory(const Options& options,
                                                const AuditDependencies& dependencies,
                                                const Console& console, AuditState& state) {
    std::vector<Repository> inventories;
    for (const std::string& organization : options.organizations) {
        if (options.verbose) console.print_error("[inventory] " + organization);
        LeakExpected<std::vector<Repository>> listed =
            leak::list_organization_repositories(organization, dependencies.command_runner);
        if (!listed) return Unexpected(std::move(listed).error());
        std::ranges::move(*listed, std::back_inserter(inventories));
    }
    state.repositories = unique_repositories(std::move(inventories));
    for (const Repository& repository : state.repositories)
        state.inventory_names.push_back(common::to_lower(repository.name_with_owner));
    state.target_organizations = lowercase_all(options.target_organizations);
    for (const Repository& repository : state.repositories) {
        if (is_target(state, repository.name_with_owner))
            state.target_repositories.push_back(repository);
    }
    std::ranges::stable_sort(
        state.target_repositories, [](const Repository& left, const Repository& right) {
            return common::locale_compare(left.name_with_owner, right.name_with_owner) < 0;
        });
    std::ranges::copy_if(state.target_repositories, std::back_inserter(state.public_repositories),
                         is_public);
    return {};
}

[[nodiscard]] LeakExpected<void> read_keywords(const Options& options, AuditState& state) {
    if (options.keywords_file) {
        LeakExpected<leak::KeywordConfig> config =
            leak::load_keyword_config(*options.keywords_file);
        if (!config) return Unexpected(std::move(config).error());
        state.local_config = std::move(*config);
    }
    const leak::CategoryModes& categories = state.local_config.categories;
    LeakExpected<std::vector<Keyword>> derived =
        leak::derive_private_repository_keywords(state.repositories);
    if (!derived) return Unexpected(std::move(derived).error());
    LeakExpected<std::vector<Keyword>> keywords = merge_keywords(
        leak::active_keywords(state.local_config.keywords, categories), std::move(*derived));
    if (!keywords) return Unexpected(std::move(keywords).error());
    state.keywords = std::move(*keywords);
    // 組込みの検出器 (private-ip / local-path) は辞書に語が無くても動く。既定は advisory。
    state.detectors = leak::active_detectors(categories);
    // 監査は --workspace の配下を走査するので、そのパス自体もワークスペースルートとして扱う。
    std::vector<std::string> roots = state.local_config.workspace_roots;
    roots.push_back(*options.workspace_path);
    LeakExpected<std::vector<std::string>> normalized_roots =
        leak::normalize_workspace_roots(roots);
    if (!normalized_roots) return Unexpected(std::move(normalized_roots).error());
    state.exclusions.workspace_roots = std::move(*normalized_roots);
    if (state.keywords.empty()) {
        return leak::make_failure(
            LeakError::InvalidArgument,
            "No keywords available from the local config or private repository inventory.");
    }
    return {};
}

[[nodiscard]] LeakExpected<void> scan_metadata(AuditState& state) {
    LeakExpected<std::vector<leak::MetadataFinding>> metadata =
        leak::scan_public_repository_metadata(state.public_repositories, state.keywords);
    if (!metadata) return Unexpected(std::move(metadata).error());
    for (leak::MetadataFinding& finding : *metadata) {
        state.findings.push_back(AuditFinding{.repository = std::move(finding.repository),
                                              .surface = Surface::Metadata,
                                              .field = std::move(finding.field),
                                              .path = {},
                                              .line = 0,
                                              .keyword_ids = std::move(finding.keyword_ids),
                                              .kinds = {}});
    }
    return {};
}

[[nodiscard]] LeakExpected<void> add_visibility_error(AuditState& state,
                                                      std::string_view name_with_owner) {
    // 公開と確かめられていないので、文言は固定のものになる (元の失敗の詳細は載らない)。
    LeakExpected<AuditFailure> failure = audit_error_checked(
        "visibility", unconfirmed_repository(name_with_owner), {}, state.keywords, {});
    if (!failure) return Unexpected(std::move(failure).error());
    state.errors.push_back(std::move(*failure));
    return {};
}

// 一覧に無い名前の checkout は、改名された可能性がある。gh に今の名前を尋ね、一覧にあればその
// 名前に直す。 尋ねられない・一覧に無いときは、公開かどうか分からないので errors に積む。
[[nodiscard]] LeakExpected<void> resolve_renamed_checkouts(const AuditDependencies& dependencies,
                                                           AuditState& state) {
    for (WorkspaceRepository& checkout : state.workspace_repositories) {
        if (in_inventory(state, checkout.name_with_owner) ||
            !is_target(state, checkout.name_with_owner)) {
            continue;
        }
        const LeakExpected<std::optional<Repository>> resolved =
            leak::view_repository(checkout.name_with_owner, dependencies.command_runner);
        if (resolved && *resolved && in_inventory(state, (*resolved)->name_with_owner)) {
            checkout.name_with_owner = (*resolved)->name_with_owner;
            continue;
        }
        const LeakExpected<void> added = add_visibility_error(state, checkout.name_with_owner);
        if (!added) return Unexpected(added.error());
    }
    return {};
}

[[nodiscard]] LeakExpected<void> scan_checkouts(const Options& options,
                                                const AuditDependencies& dependencies,
                                                const Console& console, AuditState& state) {
    const CheckoutScanConfig config{
        .ignore_patterns = state.local_config.ignore_patterns,
        .detectors = state.detectors,
        .exclusions = state.exclusions,
        .read_tracked_files =
            [&](std::string_view repository_path) {
                return leak::list_tracked_files(repository_path, dependencies.command_runner);
            },
        .scan_tracked_files = {},
        .on_scan =
            [&](const Repository& repository) {
                if (!options.verbose) return;
                const LeakExpected<std::string> reference =
                    reference_checked(repository, state.keywords);
                if (!reference) return;
                console.print_error("[scan] " + *reference + " (" +
                                    std::string(leak::to_string(repository.visibility)) + ")");
            },
    };
    for (const Repository& repository : state.target_repositories) {
        LeakExpected<CheckoutScanResult> result = scan_checkouts_checked(
            repository, state.workspace_repositories, state.keywords, config);
        if (!result) return Unexpected(std::move(result).error());
        std::ranges::move(result->public_findings, std::back_inserter(state.findings));
        std::ranges::move(result->errors, std::back_inserter(state.errors));
        state.metrics.local_public_repositories_scanned +=
            result->local_public_repositories_scanned;
        state.metrics.local_private_repositories_scanned +=
            result->local_private_repositories_scanned;
        state.metrics.private_findings_ignored += result->private_findings_ignored;
    }
    return {};
}

// 一覧に無いままの checkout (target の organization のもの) を数え、まだ errors に無ければ積む。
[[nodiscard]] LeakExpected<void> report_unclassified_checkouts(AuditState& state) {
    std::vector<std::string> visibility_error_repositories;
    for (const AuditFailure& failure : state.errors) {
        if (failure.stage == "visibility")
            visibility_error_repositories.push_back(common::to_lower(failure.repository));
    }
    for (const WorkspaceRepository& checkout : state.workspace_repositories) {
        if (!is_target(state, checkout.name_with_owner) ||
            in_inventory(state, checkout.name_with_owner)) {
            continue;
        }
        ++state.metrics.unclassified_local_repositories;
        const LeakExpected<std::string> reference =
            reference_checked(unconfirmed_repository(checkout.name_with_owner), state.keywords);
        if (!reference) return Unexpected(reference.error());
        if (contains(visibility_error_repositories, common::to_lower(*reference))) continue;
        const LeakExpected<void> added = add_visibility_error(state, checkout.name_with_owner);
        if (!added) return Unexpected(added.error());
    }
    return {};
}

[[nodiscard]] std::vector<leak::CountedFindingView> counted_views(
    std::span<const AuditFinding> findings) {
    std::vector<leak::CountedFindingView> views;
    views.reserve(findings.size());
    for (const AuditFinding& finding : findings) {
        views.push_back(
            leak::CountedFindingView{.repository = finding.repository, .kinds = finding.kinds});
    }
    return views;
}

[[nodiscard]] LeakExpected<AuditReport> build_report(const Options& options, AuditState state) {
    AuditReport report;
    report.script = "github-public-leak-audit";
    report.scope = "public metadata and Git-tracked files in existing local workspace repositories";

    LeakExpected<std::vector<std::string>> organizations =
        redact_all(options.organizations, state.keywords);
    if (!organizations) return Unexpected(std::move(organizations).error());
    report.organizations = std::move(*organizations);
    LeakExpected<std::vector<std::string>> target_organizations =
        redact_all(options.target_organizations, state.keywords);
    if (!target_organizations) return Unexpected(std::move(target_organizations).error());
    report.target_organizations = std::move(*target_organizations);

    std::vector<std::string> workspace_names;
    for (const WorkspaceRepository& checkout : state.workspace_repositories)
        workspace_names.push_back(common::to_lower(checkout.name_with_owner));
    for (const Repository& repository : state.public_repositories) {
        if (contains(workspace_names, common::to_lower(repository.name_with_owner))) continue;
        LeakExpected<std::string> name =
            leak::redact_keyword_values(repository.name_with_owner, state.keywords);
        if (!name) return Unexpected(std::move(name).error());
        report.public_repositories_missing_locally.push_back(std::move(*name));
    }

    // 件数は、ゲート側と advisory を分ける前の全所見で数える。
    const std::vector<leak::CountedFindingView> views = counted_views(state.findings);
    state.metrics.findings_by_category = leak::count_by_kind(views);
    state.metrics.findings_by_repository = leak::count_by_repository_and_kind(views);

    const leak::CategoryModes& categories = state.local_config.categories;
    for (AuditFinding& finding : state.findings) {
        const std::vector<leak::FindingKind> kinds = leak::finding_kinds(finding.kinds);
        const bool enforced = std::ranges::any_of(kinds, [&](leak::FindingKind kind) {
            return leak::is_enforced_kind(kind, categories);
        });
        (enforced ? report.findings : report.advisory_findings).push_back(std::move(finding));
    }

    state.metrics.public_repositories_missing_locally =
        report.public_repositories_missing_locally.size();
    state.metrics.keyword_labels_checked = state.keywords.size();
    for (const leak::Detector& detector : state.detectors)
        state.metrics.detectors_checked.push_back(detector.id);
    state.metrics.advisory_findings = report.advisory_findings.size();
    report.errors = std::move(state.errors);
    report.metrics = std::move(state.metrics);
    // 判定であって定数ではない。所見があるのに true だと、JSON を読む側は「通過」と読む。
    report.gate = is_audit_clean(report.findings, report.errors);
    return report;
}

[[nodiscard]] LeakExpected<AuditReport> run_audit_checked(const Options& options,
                                                          const AuditDependencies& dependencies,
                                                          const Console& console) {
    if (!options.workspace_path)
        return leak::make_failure(LeakError::InvalidArgument, "--workspace is required.");
    AuditState state;
    LeakExpected<void> step = read_inventory(options, dependencies, console, state);
    if (!step) return Unexpected(std::move(step).error());
    step = read_keywords(options, state);
    if (!step) return Unexpected(std::move(step).error());
    step = scan_metadata(state);
    if (!step) return Unexpected(std::move(step).error());

    LeakExpected<std::vector<WorkspaceRepository>> workspace_repositories =
        leak::list_workspace_repositories(*options.workspace_path, dependencies.command_runner);
    if (!workspace_repositories) return Unexpected(std::move(workspace_repositories).error());
    state.workspace_repositories = std::move(*workspace_repositories);

    step = resolve_renamed_checkouts(dependencies, state);
    if (!step) return Unexpected(std::move(step).error());
    step = scan_checkouts(options, dependencies, console, state);
    if (!step) return Unexpected(std::move(step).error());
    step = report_unclassified_checkouts(state);
    if (!step) return Unexpected(std::move(step).error());
    return build_report(options, std::move(state));
}

} // namespace

std::string_view to_string(Surface surface) noexcept {
    switch (surface) {
        case Surface::Metadata: return "metadata";
        case Surface::LocalTrackedFiles: return "local-tracked-files";
    }
    return "metadata";
}

LeakExpected<ClassifiedFindings> classify_repository_findings(
    const Repository& repository, std::span<const leak::Finding> repository_findings,
    std::span<const Keyword> keywords) noexcept {
    return common::guard_boundary(LeakError::Internal, [&] {
        return classify_checked(repository, repository_findings, keywords);
    });
}

LeakExpected<std::string> repository_audit_reference(const Repository& repository,
                                                     std::span<const Keyword> keywords) noexcept {
    return common::guard_boundary(LeakError::Internal,
                                  [&] { return reference_checked(repository, keywords); });
}

LeakExpected<AuditFailure> create_repository_audit_error(
    std::string_view stage, const Repository& repository, std::string_view message,
    std::span<const Keyword> keywords, std::span<const std::string> private_paths) noexcept {
    return common::guard_boundary(LeakError::Internal, [&] {
        return audit_error_checked(stage, repository, message, keywords, private_paths);
    });
}

LeakExpected<CheckoutScanResult> scan_repository_checkouts(
    const Repository& repository, std::span<const WorkspaceRepository> workspace_repositories,
    std::span<const Keyword> keywords, const CheckoutScanConfig& config) noexcept {
    return common::guard_boundary(LeakError::Internal, [&] {
        return scan_checkouts_checked(repository, workspace_repositories, keywords, config);
    });
}

bool is_audit_clean(std::span<const AuditFinding> findings,
                    std::span<const AuditFailure> errors) noexcept {
    return findings.empty() && errors.empty();
}

LeakExpected<AuditReport> run_audit(const Options& options, const AuditDependencies& dependencies,
                                    const Console& console) noexcept {
    return common::guard_boundary(
        LeakError::Internal, [&] { return run_audit_checked(options, dependencies, console); });
}

} // namespace aiformat::public_leak_audit
