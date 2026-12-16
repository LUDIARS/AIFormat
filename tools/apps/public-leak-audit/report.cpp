#include "aiformat/leak/report_json.h"
#include "aiformat/public_leak_audit/audit.h"

#include <algorithm>
#include <utility>

// レポートの出力 (JSON と、人が読む形)。移行元: scripts/github-public-leak-audit.mjs の
// printHumanReport / printCategoryCounts と、runAudit が返すオブジェクトの形。

namespace aiformat::public_leak_audit {

namespace {

using common::Json;
using leak_cli::Console;

// 人が読む形で場所を出す所見の上限。超えた分は件数だけを出す (全件は JSON のレポートにある)。
constexpr std::size_t kHumanFindingLimit = 100;

[[nodiscard]] Json string_array(std::span<const std::string> values) {
    Json array = Json::array();
    for (const std::string& value : values) array.push_back(value);
    return array;
}

[[nodiscard]] Json findings_to_json(std::span<const AuditFinding> findings) {
    Json array = Json::array();
    for (const AuditFinding& finding : findings) array.push_back(to_json(finding));
    return array;
}

[[nodiscard]] std::string join(std::span<const std::string> parts, std::string_view separator) {
    std::string joined;
    for (std::size_t index = 0; index < parts.size(); ++index) {
        if (index > 0) joined.append(separator);
        joined.append(parts[index]);
    }
    return joined;
}

// "kind=件数, kind=件数"。
[[nodiscard]] std::string format_kind_counts(const leak::KindCounts& counts) {
    std::string text;
    for (std::size_t index = 0; index < counts.size(); ++index) {
        if (index > 0) text.append(", ");
        text.append(leak::to_string(counts[index].first))
            .append("=")
            .append(std::to_string(counts[index].second));
    }
    return text;
}

// 種類別・リポジトリ別の件数だけを出す。advisory の所見の場所は JSON のレポートにだけ置く。
void print_category_counts(const AuditMetrics& metrics, const Console& console) {
    if (metrics.findings_by_category.empty()) return;
    console.print("Findings by category: " + format_kind_counts(metrics.findings_by_category));
    console.print("Advisory findings (not gating): " + std::to_string(metrics.advisory_findings));
    for (const auto& [repository, counts] : metrics.findings_by_repository)
        console.print("  " + repository + ": " + format_kind_counts(counts));
}

void print_finding(const AuditFinding& finding, const Console& console) {
    const std::string ids = " [" + join(finding.keyword_ids, ", ") + "]";
    if (finding.surface == Surface::Metadata) {
        console.print_error("  " + finding.repository + " metadata:" + finding.field + ids);
    } else {
        console.print_error("  " + finding.repository + "/" + finding.path + ":" +
                            std::to_string(finding.line) + ids);
    }
}

} // namespace

Json to_json(const AuditFinding& finding) {
    Json json = Json::object();
    json["repository"] = finding.repository;
    json["surface"] = std::string(to_string(finding.surface));
    if (finding.surface == Surface::Metadata) {
        json["field"] = finding.field;
        json["keywordIds"] = string_array(finding.keyword_ids);
        return json;
    }
    json["path"] = finding.path;
    json["line"] = finding.line;
    json["keywordIds"] = string_array(finding.keyword_ids);
    // 従来の語だけの所見は kinds を持たない。
    if (!finding.kinds.empty()) {
        Json kinds = Json::array();
        for (const leak::FindingKind kind : finding.kinds)
            kinds.push_back(std::string(leak::to_string(kind)));
        json["kinds"] = std::move(kinds);
    }
    return json;
}

Json to_json(const AuditReport& report) {
    Json errors = Json::array();
    for (const AuditFailure& failure : report.errors) {
        Json json = Json::object();
        json["stage"] = failure.stage;
        json["repository"] = failure.repository;
        json["message"] = failure.message;
        errors.push_back(std::move(json));
    }
    Json skipped = Json::object();
    skipped["publicRepositoriesMissingLocally"] =
        string_array(report.public_repositories_missing_locally);

    const AuditMetrics& source = report.metrics;
    Json metrics = Json::object();
    metrics["localPublicRepositoriesScanned"] = source.local_public_repositories_scanned;
    metrics["localPrivateRepositoriesScanned"] = source.local_private_repositories_scanned;
    metrics["privateFindingsIgnored"] = source.private_findings_ignored;
    metrics["publicRepositoriesMissingLocally"] = source.public_repositories_missing_locally;
    metrics["unclassifiedLocalRepositories"] = source.unclassified_local_repositories;
    metrics["keywordLabelsChecked"] = source.keyword_labels_checked;
    metrics["detectorsChecked"] = string_array(source.detectors_checked);
    metrics["advisoryFindings"] = source.advisory_findings;
    metrics["findingsByCategory"] = leak::to_json(source.findings_by_category);
    metrics["findingsByRepository"] = leak::to_json(source.findings_by_repository);

    Json json = Json::object();
    json["script"] = report.script;
    json["gate"] = report.gate;
    json["scope"] = report.scope;
    json["organizations"] = string_array(report.organizations);
    json["targetOrganizations"] = string_array(report.target_organizations);
    json["findings"] = findings_to_json(report.findings);
    // 種類の扱いが advisory の所見。ゲートは落とさない。場所は持つが値は持たない。
    json["advisoryFindings"] = findings_to_json(report.advisory_findings);
    json["errors"] = std::move(errors);
    json["skipped"] = std::move(skipped);
    json["metrics"] = std::move(metrics);
    return json;
}

void print_human_report(const AuditReport& report, const Console& console) {
    const AuditMetrics& metrics = report.metrics;
    console.print("Scope: " + report.scope);
    console.print("Organizations: " + join(report.organizations, ", "));
    console.print("Target organizations: " + join(report.target_organizations, ", "));
    console.print("Local public repositories scanned: " +
                  std::to_string(metrics.local_public_repositories_scanned));
    console.print("Local private repositories scanned: " +
                  std::to_string(metrics.local_private_repositories_scanned));
    console.print("Private findings ignored: " + std::to_string(metrics.private_findings_ignored));
    console.print("Public repositories missing locally: " +
                  std::to_string(metrics.public_repositories_missing_locally));
    console.print("Keyword labels checked: " + std::to_string(metrics.keyword_labels_checked));
    print_category_counts(metrics, console);
    if (report.findings.empty()) {
        console.print("CLEAN: no public private-reference findings.");
    } else {
        console.print_error("FOUND: " + std::to_string(report.findings.size()) +
                            " public private-reference finding(s).");
        const std::size_t shown = std::min(report.findings.size(), kHumanFindingLimit);
        for (const AuditFinding& finding : std::span(report.findings).first(shown))
            print_finding(finding, console);
        if (report.findings.size() > kHumanFindingLimit) {
            console.print_error("  ... " +
                                std::to_string(report.findings.size() - kHumanFindingLimit) +
                                " more; see the local JSON report.");
        }
    }
    for (const AuditFailure& failure : report.errors)
        console.print_error("INCOMPLETE: " + failure.stage + ": " + failure.message);
}

int audit_exit_code(const AuditReport& report) noexcept {
    if (!report.errors.empty()) return 2;
    if (!report.findings.empty()) return 1;
    return 0;
}

} // namespace aiformat::public_leak_audit
