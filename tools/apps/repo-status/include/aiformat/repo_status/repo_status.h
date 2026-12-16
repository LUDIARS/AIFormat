#pragma once

#include "aiformat/common/error.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// aiformat-repo-status の本体。scripts/repo-status.mjs と scripts/lib/workspace-root.mjs の移植。
// ワークスペースの直下にある git リポジトリごとに、コミットしていない変更を数えて一覧にする。

namespace aiformat::repo_status {

// ワークスペースのルートを指す環境変数の名前。
inline constexpr std::string_view kWorkspaceRootVariable = "LUDIARS_BASE";

// コマンドラインの指定。知らない引数は無視する (Node 版と同じ)。
struct Options {
    bool show_all = false; // --all: 変更の無いリポジトリも表示する
    bool verbose = false;  // -v / --verbose: 変更のあるファイルも表示する
    bool json = false;     // --json: JSON で出力する
};

[[nodiscard]] Options parse_options(std::span<const std::string> arguments) noexcept;

// 種類ごとのファイル (git が出したパスのまま。引用符付きの表記や `old -> new` を含む)。
struct ChangedFiles {
    std::vector<std::string> modified{};
    std::vector<std::string> untracked{};
    std::vector<std::string> staged{};
};

// `git status --porcelain` の出力を種類ごとに分ける。1 行は `XY <path>`。
// - staged: X が空白でも `?` でもない
// - modified: Y が `M` か `D`
// - untracked: X が `?`
// 1 つの行が staged と modified の両方に入ることがある (`MM` など)。
[[nodiscard]] ChangedFiles parse_porcelain_status(std::string_view output);

// upstream との差。
struct AheadBehind {
    std::uint64_t ahead = 0;
    std::uint64_t behind = 0;
};

// `git rev-list --left-right --count <upstream>...HEAD` の出力 (`<behind>\t<ahead>`) を読む。
// 空白で区切った 2 つの 10 進の数でなければ、どちらも 0 にする。
[[nodiscard]] AheadBehind parse_ahead_behind(std::string_view output);

// 1 つのリポジトリの状態。
struct RepositoryStatus {
    std::string name{};   // ディレクトリ名
    std::string branch{}; // ブランチ名。無ければ "(detached)"
    AheadBehind tracking{};
    ChangedFiles files{};

    // 変更が 1 つも無い (upstream との差は見ない)。
    [[nodiscard]] bool clean() const noexcept {
        return files.modified.empty() && files.untracked.empty() && files.staged.empty();
    }
};

// directory (git リポジトリ) の状態を、git を子プロセスで呼んで調べる。
// git が失敗した項目は、Node 版と同じく空として扱う (ブランチは "(detached)"、変更なし、差は 0)。
[[nodiscard]] RepositoryStatus analyze_repository(const std::filesystem::path& directory);

// workspace_root の直下で `.git` を持つディレクトリを調べ、変更のあるものを先に、その中は名前順
// (String.prototype.localeCompare に当たる順) に並べて返す。
// 失敗は FileReadFailed (workspace_root を読めない)。
[[nodiscard]] common::CommonExpected<std::vector<RepositoryStatus>> collect_repositories(
    const std::filesystem::path& workspace_root) noexcept;

// `--json` の出力 (JSON.stringify(repos, null, 2) と同じ形。末尾に改行 1 つ)。
[[nodiscard]] common::CommonExpected<std::string> render_json(
    std::span<const RepositoryStatus> repositories) noexcept;

// 端末向けの出力 (ANSI の色付き)。
[[nodiscard]] std::string render_text(std::span<const RepositoryStatus> repositories,
                                      const Options& options);

// 出力先。text をそのまま書く (改行は呼ぶ側が入れる)。
// 借用であり、run が返るまで呼び出し側が生かしておく。
struct Console {
    std::function<void(std::string_view)> out{}; // 標準出力
    std::function<void(std::string_view)> err{}; // 標準エラー
};

// 引数を読んで実行し、プロセスの終了コードを返す。
// configured_root は環境変数 LUDIARS_BASE の値 (未設定なら空)。
// - 0: 一覧を出した
// - 1: configured_root が空か空白だけ、またはワークスペースのルートを読めない
// 失敗 (Internal) になるのは、メモリ不足など続けられないときだけ。
[[nodiscard]] common::CommonExpected<int> run(std::span<const std::string> arguments,
                                              std::string_view configured_root,
                                              const Console& console) noexcept;

} // namespace aiformat::repo_status
