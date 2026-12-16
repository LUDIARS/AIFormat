#include "aiformat/leak/category_policy.h"

#include "aiformat/common/text.h"

#include <algorithm>

namespace aiformat::leak {

namespace {

constexpr std::string_view kUnknownRepository = "(unknown)";

void count_kind(KindCounts& counts, FindingKind kind) {
    const auto existing = std::ranges::find(counts, kind, &KindCounts::value_type::first);
    if (existing != counts.end()) {
        ++existing->second;
    } else {
        counts.emplace_back(kind, 1);
    }
}

[[nodiscard]] std::vector<CountedFindingView> to_counted_views(std::span<const Finding> findings) {
    std::vector<CountedFindingView> views;
    views.reserve(findings.size());
    for (const Finding& finding : findings) {
        views.push_back(CountedFindingView{.repository = std::nullopt, .kinds = finding.kinds});
    }
    return views;
}

} // namespace

std::vector<FindingKind> finding_kinds(std::span<const FindingKind> kinds) {
    if (kinds.empty()) return {FindingKind::Keyword};
    return {kinds.begin(), kinds.end()};
}

std::vector<FindingKind> finding_kinds(const Finding& finding) {
    return finding_kinds(std::span<const FindingKind>{finding.kinds});
}

bool is_enforced_kind(FindingKind kind, const CategoryModes& categories) noexcept {
    return kind == FindingKind::Keyword || category_mode(categories, kind) == CategoryMode::Enforce;
}

PartitionedFindings partition_findings(std::span<const Finding> findings,
                                       const CategoryModes& categories) {
    PartitionedFindings partitioned;
    for (const Finding& finding : findings) {
        const std::vector<FindingKind> kinds = finding_kinds(finding);
        const bool enforced = std::ranges::any_of(
            kinds, [&](FindingKind kind) { return is_enforced_kind(kind, categories); });
        (enforced ? partitioned.enforced : partitioned.advisory).push_back(finding);
    }
    return partitioned;
}

std::vector<Keyword> active_keywords(std::span<const Keyword> keywords,
                                     const CategoryModes& categories) {
    std::vector<Keyword> active;
    for (const Keyword& keyword : keywords) {
        if (keyword.category && category_mode(categories, *keyword.category) == CategoryMode::Off)
            continue;
        active.push_back(keyword);
    }
    return active;
}

std::vector<Detector> active_detectors(const CategoryModes& categories) {
    return enabled_builtin_detectors(categories);
}

KindCounts count_by_kind(std::span<const CountedFindingView> findings) {
    KindCounts counts;
    for (const CountedFindingView& finding : findings) {
        for (const FindingKind kind : finding_kinds(finding.kinds)) count_kind(counts, kind);
    }
    std::ranges::stable_sort(counts, [](const auto& left, const auto& right) {
        return common::locale_compare(to_string(left.first), to_string(right.first)) < 0;
    });
    return counts;
}

KindCounts count_by_kind(std::span<const Finding> findings) {
    return count_by_kind(to_counted_views(findings));
}

RepositoryKindCounts count_by_repository_and_kind(std::span<const CountedFindingView> findings) {
    RepositoryKindCounts by_repository;
    for (const CountedFindingView& finding : findings) {
        const std::string_view repository = finding.repository.value_or(kUnknownRepository);
        auto entry =
            std::ranges::find(by_repository, repository, &RepositoryKindCounts::value_type::first);
        if (entry == by_repository.end()) {
            by_repository.emplace_back(std::string(repository), KindCounts{});
            entry = std::prev(by_repository.end());
        }
        for (const FindingKind kind : finding_kinds(finding.kinds)) count_kind(entry->second, kind);
    }
    std::ranges::stable_sort(by_repository, [](const auto& left, const auto& right) {
        return common::locale_compare(left.first, right.first) < 0;
    });
    return by_repository;
}

} // namespace aiformat::leak
