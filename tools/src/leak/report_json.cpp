#include "aiformat/leak/report_json.h"

#include <string>

namespace aiformat::leak {

namespace {

using common::Json;

[[nodiscard]] Json string_array(std::span<const std::string> values) {
    Json array = Json::array();
    for (const std::string& value : values) array.push_back(value);
    return array;
}

} // namespace

Json to_json(const Finding& finding) {
    Json json = Json::object();
    json["file"] = finding.file;
    json["line"] = finding.line;
    json["keywordIds"] = string_array(finding.keyword_ids);
    // 従来の語だけの所見は kinds を持たない。
    if (!finding.kinds.empty()) {
        Json kinds = Json::array();
        for (const FindingKind kind : finding.kinds) kinds.push_back(std::string(to_string(kind)));
        json["kinds"] = std::move(kinds);
    }
    if (finding.content) json["content"] = *finding.content;
    return json;
}

Json to_json(std::span<const Finding> findings) {
    Json array = Json::array();
    for (const Finding& finding : findings) array.push_back(to_json(finding));
    return array;
}

Json to_json(const CommitFinding& finding) {
    Json json = Json::object();
    json["commit"] = finding.commit;
    json["keywordIds"] = string_array(finding.keyword_ids);
    return json;
}

Json to_json(const MetadataFinding& finding) {
    Json json = Json::object();
    json["repository"] = finding.repository;
    json["surface"] = finding.surface;
    json["field"] = finding.field;
    json["keywordIds"] = string_array(finding.keyword_ids);
    return json;
}

Json to_json(const KindCounts& counts) {
    Json json = Json::object();
    for (const auto& [kind, count] : counts) json[std::string(to_string(kind))] = count;
    return json;
}

Json to_json(const RepositoryKindCounts& counts) {
    Json json = Json::object();
    for (const auto& [repository, kind_counts] : counts) json[repository] = to_json(kind_counts);
    return json;
}

Json to_json(const HistoryReport& report) {
    Json findings = Json::array();
    for (const HistoryFinding& finding : report.findings) {
        Json json = Json::object();
        json["repository"] = finding.repository;
        json["surface"] = finding.surface;
        json["commit"] = finding.commit;
        json["keywordIds"] = string_array(finding.keyword_ids);
        findings.push_back(std::move(json));
    }
    Json errors = Json::array();
    for (const HistoryError& error : report.errors) {
        Json json = Json::object();
        json["stage"] = error.stage;
        json["repository"] = error.repository;
        json["message"] = error.message;
        errors.push_back(std::move(json));
    }
    Json metrics = Json::object();
    metrics["publicRepositoriesScanned"] = report.metrics.public_repositories_scanned;
    metrics["checkoutsScanned"] = report.metrics.checkouts_scanned;
    metrics["findingCount"] = report.metrics.finding_count;

    Json json = Json::object();
    json["script"] = report.script;
    json["gate"] = report.gate;
    json["scope"] = report.scope;
    json["findings"] = std::move(findings);
    json["errors"] = std::move(errors);
    json["metrics"] = std::move(metrics);
    return json;
}

} // namespace aiformat::leak
