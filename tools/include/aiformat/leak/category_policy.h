#pragma once

#include "aiformat/leak/host_identifiers.h"
#include "aiformat/leak/keyword_config.h"
#include "aiformat/leak/scanner.h"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// 所見を種類ごとの扱い (advisory / enforce / off) で振り分ける。移行元:
// scripts/leak-checker/category-policy.mjs。
//
// category の無い従来の語 (keyword) と、非公開リポジトリ名から導いた語は常にゲートを落とす。
// 新しい種類 (private-ip / local-path / machine-name / site-name) は、辞書の categories で enforce
// にしたときだけ落とす。

namespace aiformat::leak {

// 所見の種類の並び。kinds が空 (従来の語だけ) なら { Keyword }。
[[nodiscard]] std::vector<FindingKind> finding_kinds(std::span<const FindingKind> kinds);
[[nodiscard]] std::vector<FindingKind> finding_kinds(const Finding& finding);

[[nodiscard]] bool is_enforced_kind(FindingKind kind,
                                    const CategoryModes& categories = {}) noexcept;

struct PartitionedFindings {
    std::vector<Finding> enforced{};
    std::vector<Finding> advisory{};
};

// 1 行に複数の種類が当たったら、どれか 1 つでも enforce ならゲート側 (enforced) に置く。
[[nodiscard]] PartitionedFindings partition_findings(std::span<const Finding> findings,
                                                     const CategoryModes& categories = {});

// Off の種類の固定語を外す。
[[nodiscard]] std::vector<Keyword> active_keywords(std::span<const Keyword> keywords,
                                                   const CategoryModes& categories = {});

[[nodiscard]] std::vector<Detector> active_detectors(const CategoryModes& categories = {});

// 件数の集計に要る、所見 1 件の部分。repository が無い所見は "(unknown)" に数える。
struct CountedFindingView {
    std::optional<std::string_view> repository{};
    std::span<const FindingKind> kinds{}; // 空なら従来の語
};

using KindCounts = std::vector<std::pair<FindingKind, std::size_t>>;
using RepositoryKindCounts = std::vector<std::pair<std::string, KindCounts>>;

// 種類別の件数。1 所見に複数の種類があればそれぞれに数える。種類の名前の順 (locale_compare)
// に並べる。
[[nodiscard]] KindCounts count_by_kind(std::span<const CountedFindingView> findings);
[[nodiscard]] KindCounts count_by_kind(std::span<const Finding> findings);

// リポジトリ別 × 種類別の件数。リポジトリ名の順 (locale_compare)
// に並べ、種類は最初に現れた順のまま。 値は持たず、公開リポジトリ名 (伏せ字済み) だけを鍵にする。
[[nodiscard]] RepositoryKindCounts count_by_repository_and_kind(
    std::span<const CountedFindingView> findings);

} // namespace aiformat::leak
