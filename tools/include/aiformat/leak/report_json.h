#pragma once

#include "aiformat/common/json.h"
#include "aiformat/leak/category_policy.h"
#include "aiformat/leak/git_history.h"
#include "aiformat/leak/github_repositories.h"
#include "aiformat/leak/history_audit.h"
#include "aiformat/leak/scanner.h"

#include <span>

// 所見とレポートを、Node 版が JSON.stringify で出していたのと同じキー名・同じ並びの JSON にする。
// 文字列にするときは common::serialize_json を使う。確保に失敗すると std::bad_alloc を投げる。

namespace aiformat::leak {

// { file, line, keywordIds, kinds?, content? }
[[nodiscard]] common::Json to_json(const Finding& finding);
[[nodiscard]] common::Json to_json(std::span<const Finding> findings);

// { commit, keywordIds }
[[nodiscard]] common::Json to_json(const CommitFinding& finding);

// { repository, surface, field, keywordIds }
[[nodiscard]] common::Json to_json(const MetadataFinding& finding);

// { "<種類>": <件数>, ... }
[[nodiscard]] common::Json to_json(const KindCounts& counts);
// { "<リポジトリ>": { "<種類>": <件数>, ... }, ... }
[[nodiscard]] common::Json to_json(const RepositoryKindCounts& counts);

// { script, gate, scope, findings, errors, metrics }
[[nodiscard]] common::Json to_json(const HistoryReport& report);

} // namespace aiformat::leak
