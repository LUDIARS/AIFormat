#pragma once

#include "aiformat/common/json.h"
#include "aiformat/leak/error.h"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// ホストを特定できる記述 (LAN / Tailscale の IP、PC のフルパス) を 1 行から見つける組込み検出器。
// 移行元: scripts/leak-checker/host-identifiers.mjs。Revisor (src/host-identifiers.mjs)
// が同じ規則を持つ。 規則を変えるときは Node 版・Revisor と揃える。
//
// 検出器は「当たったか」だけを返す。値そのものを返す口は作らない (所見は種類と場所だけに限る)。

namespace aiformat::leak {

// 所見の種類。Keyword は category の無い従来の語。
enum class FindingKind : std::uint8_t { Keyword, PrivateIp, LocalPath, MachineName, SiteName };

// "keyword" / "private-ip" / "local-path" / "machine-name" / "site-name"。
[[nodiscard]] std::string_view to_string(FindingKind kind) noexcept;
[[nodiscard]] std::optional<FindingKind> finding_kind_from_string(std::string_view name) noexcept;

// 組込み検出器の種類。
inline constexpr std::array<FindingKind, 2> kBuiltinDetectorKinds = {FindingKind::PrivateIp,
                                                                     FindingKind::LocalPath};
// 辞書の keywords に category で付ける固定語の種類。
inline constexpr std::array<FindingKind, 2> kKeywordCategoryKinds = {FindingKind::MachineName,
                                                                     FindingKind::SiteName};

// 種類ごとの扱い。
enum class CategoryMode : std::uint8_t { Advisory, Enforce, Off };

[[nodiscard]] std::string_view to_string(CategoryMode mode) noexcept;

// 種類ごとの扱いの表。書かれていない種類は Advisory。
struct CategoryModes {
    CategoryMode private_ip = CategoryMode::Advisory;
    CategoryMode local_path = CategoryMode::Advisory;
    CategoryMode machine_name = CategoryMode::Advisory;
    CategoryMode site_name = CategoryMode::Advisory;
};

// kind の扱いを返す。FindingKind::Keyword は表に無いので nullopt。
[[nodiscard]] std::optional<CategoryMode> category_mode(const CategoryModes& modes,
                                                        FindingKind kind) noexcept;

// 組込み検出器。id は所見の keywordIds に載る名前 (種類の名前と同じ)。
struct Detector {
    std::string id{};
    FindingKind kind = FindingKind::PrivateIp;
};

// private / Tailscale / link-local の具体的なホストアドレスを含むか。`/24` のような CIDR
// 表記は対象外。
[[nodiscard]] bool contains_private_ip(std::string_view line) noexcept;

// PC のフルパスを含むか。Windows のドライブ絶対パス、`/Users/<名前>/`、`/home/<名前>/`。
// プレースホルダ・`${VAR}`・`%VAR%`・`~` 始まりは対象外。
[[nodiscard]] bool contains_local_path(std::string_view line) noexcept;

// detector の種類に応じて contains_private_ip / contains_local_path を呼ぶ。ほかの種類は false。
[[nodiscard]] bool detector_matches(const Detector& detector, std::string_view line) noexcept;

// 語ファイルの workspaceRoots を検証して正規化する (区切りを `/` にそろえ、小文字にする)。
// キーが無いときは呼ばずに空の並びを使う。配列でない・ドライブ直下などの広すぎるルートは
// InvalidWorkspaceRoots。
[[nodiscard]] LeakExpected<std::vector<std::string>> workspace_roots_from_json(
    const common::Json& raw) noexcept;
[[nodiscard]] LeakExpected<std::vector<std::string>> normalize_workspace_roots(
    std::span<const std::string> raw) noexcept;

// 行の中の具体的な PC のフルパスが 1 つ以上あり、そのすべてがワークスペースルート配下か。
// roots は normalize_workspace_roots の結果。空なら false。
[[nodiscard]] bool local_paths_all_under_roots(std::string_view line,
                                               std::span<const std::string> roots);

// 有効な組込み検出器を返す。Off の種類は外す。
[[nodiscard]] std::vector<Detector> enabled_builtin_detectors(const CategoryModes& modes = {});

// 辞書の categories を検証して種類ごとの扱いを返す。キーが無いときは呼ばずに既定値
// (CategoryModes{}) を使う。 知らない種類・扱いは InvalidCategories
// (綴り違いで検査が消えないように、黙って捨てない)。
[[nodiscard]] LeakExpected<CategoryModes> category_modes_from_json(
    const common::Json& raw) noexcept;

} // namespace aiformat::leak
