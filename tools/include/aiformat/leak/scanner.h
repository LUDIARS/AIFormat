#pragma once

#include "aiformat/leak/error.h"
#include "aiformat/leak/host_identifiers.h"
#include "aiformat/leak/keyword_config.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// 登録語と組込み検出器でテキストとディレクトリを走査する。移行元:
// scripts/leak-checker/scanner.mjs。
//
// 所見には「どのファイルの何行目に、どの id が当たったか」だけを載せる。当たった値は載せない。
// ファイルのパスに登録語の値が入っているときは、パスの中の値も `[<id>]` に置き換える。

namespace aiformat::leak {

struct Finding {
    std::string file{};   // 区切りを `/` にそろえ、登録語の値を伏せた相対パス
    std::size_t line = 0; // 1 始まり
    std::vector<std::string> keyword_ids{}; // 当たった語の id、続けて検出器の id
    // 当たった種類。従来の語だけの所見では空 (Node 版の「kinds 無し」に当たる)。
    std::vector<FindingKind> kinds{};
    // include_content のときだけ。行の前後の空白を落とし、UTF-16 で 200 単位までに切ったもの。
    // 行の本文なので登録語の値を含み得る。利用者が明示的に求めたときだけ使う。
    std::optional<std::string> content{};
};

// 種類つきの所見の除外 (leak_exclusions.h) に使う設定。
struct ScanExclusions {
    std::vector<std::string> workspace_roots{}; // normalize_workspace_roots 済み
};

struct TextScannerConfig {
    bool include_content = false;
    std::vector<Detector> detectors{};
    std::optional<ScanExclusions> exclusions{}; // 無ければ除外しない
};

// 1 つのテキストを行ごとに調べる。
class TextScanner {
public:
    // keywords を normalize_keywords で検証する。失敗は InvalidKeywordConfig。
    [[nodiscard]] static LeakExpected<TextScanner> create(std::span<const Keyword> keywords,
                                                          TextScannerConfig config = {}) noexcept;

    // content は UTF-8。relative_path は所見の file に (値を伏せて) 載る。
    [[nodiscard]] LeakExpected<std::vector<Finding>> scan(std::string_view relative_path,
                                                          std::string_view content) const noexcept;

private:
    struct SearchableKeyword {
        Keyword keyword;
        std::string lowercase_value;
    };

    TextScanner(std::vector<Keyword> keywords, std::vector<SearchableKeyword> searchable,
                TextScannerConfig config);

    [[nodiscard]] bool is_excluded(std::optional<FindingKind> kind, std::string_view relative_path,
                                   std::string_view line) const;

    std::vector<Keyword> keywords_;
    std::vector<SearchableKeyword> searchable_;
    TextScannerConfig config_;
};

// 走査しないパスを決める (無視するディレクトリ・ファイル名・拡張子と、利用者の ignore パターン)。
class PathFilter {
public:
    // パターンは glob (`**` は区切りをまたぐ任意の並び、`*` は区切りを含まない任意の並び、`?`
    // は区切り以外の 1 文字)。 大文字小文字を区別しない。
    [[nodiscard]] static PathFilter create(std::span<const std::string> ignore_patterns = {});

    [[nodiscard]] bool should_ignore(std::string_view relative_path) const;
    // 利用者の ignore パターンのどれかに一致するか (無視するディレクトリなどは見ない)。
    [[nodiscard]] bool matches_ignore_pattern(std::string_view normalized_path) const;

private:
    enum class GlobTokenKind : std::uint8_t {
        Literal,
        AnyUnit,
        AnyUnits,
        AnyUnitsAcrossSeparators
    };
    struct GlobToken {
        GlobTokenKind kind = GlobTokenKind::Literal;
        char16_t unit = 0; // Literal のときだけ使う (大文字小文字をそろえた UTF-16 の単位)
    };
    using GlobPattern = std::vector<GlobToken>;

    explicit PathFilter(std::vector<GlobPattern> patterns);

    [[nodiscard]] static GlobPattern compile(std::string_view pattern);
    [[nodiscard]] static bool matches(const GlobPattern& pattern, std::u16string_view path);

    std::vector<GlobPattern> patterns_;
};

struct ScanDirectoryConfig {
    std::vector<std::string> ignore_patterns{};
    bool include_content = false;
    // 配下の別リポジトリ (`.git` を持つディレクトリ) に入らない。
    bool ignore_nested_repositories = false;
    // 値があれば、ディレクトリを辿らずにこの相対パスだけを調べる (git ls-files の結果を渡す)。
    std::optional<std::vector<std::string>> relative_files{};
    // 読めないディレクトリやファイルを失敗 (ScanFailed) にする。false なら読めないものを飛ばす。
    bool strict = false;
    std::vector<Detector> detectors{};
    std::optional<ScanExclusions> exclusions{};
};

// root (UTF-8 のパス) の配下を走査する。シンボリックリンクは辿らない。NUL を含むファイル (バイナリ)
// は飛ばす。 ディレクトリを辿るときは、各ディレクトリの中を名前のバイト列の昇順に辿る (Node 版は OS
// が返す順)。
[[nodiscard]] LeakExpected<std::vector<Finding>> scan_directory(
    std::string_view root, std::span<const Keyword> keywords,
    const ScanDirectoryConfig& config = {}) noexcept;

} // namespace aiformat::leak
