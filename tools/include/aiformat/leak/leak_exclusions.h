#pragma once

#include "aiformat/leak/host_identifiers.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>

// 種類つきの流出所見 (private-ip / local-path / machine-name / site-name)
// のうち、数えない所見を決める除外ルール。 移行元:
// scripts/leak-checker/leak-exclusions.mjs。Revisor (src/leak-exclusions.mjs) が同じ規則を持つ。
// category の無い従来の語には使わない (テストや生成物の中にあっても公開面に出るのは同じだから)。

namespace aiformat::leak {

// 生成レポートか (`report/` 配下、`*.html` / `*.htm` / `*.html.json`)。
[[nodiscard]] bool is_generated_report_path(std::string_view path);

// テストのファイルか (`test/`・`tests/`・`__tests__/`・`fixture/`・`fixtures/`
// 配下、`*.test.*`・`*.spec.*`)。
[[nodiscard]] bool is_test_path(std::string_view path);

// 所見 1 件の、除外の判定に要る部分。
struct HostFindingView {
    std::optional<FindingKind> kind{}; // 無い、または Keyword なら従来の語
    std::string_view path{};
    std::string_view line_text{};
};

// この種類つき所見を数えないか。従来の語は常に false。
// パスの規則はどの種類にも、ワークスペースルートの規則は local-path だけに使う。
[[nodiscard]] bool is_excluded_host_finding(const HostFindingView& finding,
                                            std::span<const std::string> workspace_roots = {});

} // namespace aiformat::leak
