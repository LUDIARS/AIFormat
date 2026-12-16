#pragma once

#include "aiformat/leak/error.h"
#include "aiformat/leak/github_repositories.h"
#include "aiformat/leak/keyword_config.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// 公開済み履歴のコミットメッセージを読む。移行元: scripts/leak-checker/git-history.mjs。
//
// 見るのはリモートに到達している ref
// だけ。ローカルにしかないコミットはまだ公開されていないので対象にしない。

namespace aiformat::leak {

struct Commit {
    std::string commit{};  // 40 桁 (SHA-1) か 64 桁 (SHA-256) の id
    std::string message{}; // 本文。登録語の値を含み得るので出力に出さない
};

// `git log -z --format=%H%n%B` の出力 (1 コミット 1 レコード、NUL 区切り) を読む。
// 読めないレコードは無視せず InvalidGitLog にする (壊れた出力を「検出なし」と誤判定しないため)。
[[nodiscard]] LeakExpected<std::vector<Commit>> parse_commit_log(
    std::string_view standard_output) noexcept;

struct PublishedCommitsConfig {
    CommandRunner command_runner{}; // 空なら run_command
    std::string remote = "origin";
    std::uint64_t limit = 0; // 0 なら全件。1 以上なら新しいほうからその件数まで
};

// リモート (remote) の ref から辿れるコミットのメッセージを読む。
[[nodiscard]] LeakExpected<std::vector<Commit>> list_published_commit_messages(
    std::string_view repository_path, const PublishedCommitsConfig& config = {}) noexcept;

struct CommitFinding {
    std::string commit{};
    std::vector<std::string>
        keyword_ids{}; // 重複を除き、UTF-16 の単位の順 (Array.prototype.sort の既定) に並べたもの
};

// 「どのコミットに、どの登録語の id が出たか」だけを返す。見つかった語そのものは返さない。
[[nodiscard]] LeakExpected<std::vector<CommitFinding>> scan_commit_messages(
    std::span<const Commit> commits, std::span<const Keyword> keywords) noexcept;

} // namespace aiformat::leak
