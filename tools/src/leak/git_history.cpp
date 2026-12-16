#include "aiformat/leak/git_history.h"

#include "aiformat/common/boundary.h"
#include "aiformat/common/text.h"
#include "aiformat/leak/scanner.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <iterator>
#include <utility>

namespace aiformat::leak {

namespace {

using common::Unexpected;

constexpr char kRecordSeparator = '\0';
constexpr std::chrono::milliseconds kGitLogTimeout = std::chrono::seconds{120};

// 元の式: /^(?:[0-9a-f]{40}|[0-9a-f]{64})$/i
[[nodiscard]] bool is_full_commit_id(std::string_view text) noexcept {
    if (text.size() != 40 && text.size() != 64) return false;
    return std::ranges::all_of(text, [](char character) noexcept {
        return (character >= '0' && character <= '9') || (character >= 'a' && character <= 'f') ||
               (character >= 'A' && character <= 'F');
    });
}

[[nodiscard]] LeakExpected<std::vector<Commit>> parse_commit_records(
    std::string_view standard_output) {
    std::vector<Commit> commits;
    std::size_t record_begin = 0;
    while (record_begin <= standard_output.size()) {
        const std::size_t separator = standard_output.find(kRecordSeparator, record_begin);
        const std::size_t record_end =
            separator == std::string_view::npos ? standard_output.size() : separator;
        const std::string_view record =
            standard_output.substr(record_begin, record_end - record_begin);
        record_begin = record_end + 1;
        if (common::trim(record).empty()) continue;

        const std::size_t newline = record.find('\n');
        const std::string_view commit = common::trim(record.substr(0, newline));
        if (!is_full_commit_id(commit)) {
            // 監査で未知のレコードを無視すると、形式の変更や壊れた出力を「検出なし」と誤判定する。読めない出力は失敗にする。
            return make_failure(LeakError::InvalidGitLog,
                                "Invalid git log output: expected a full commit id.");
        }
        commits.push_back(Commit{.commit = std::string(commit),
                                 .message = newline == std::string_view::npos
                                                ? std::string()
                                                : std::string(record.substr(newline + 1))});
    }
    return commits;
}

} // namespace

LeakExpected<std::vector<Commit>> parse_commit_log(std::string_view standard_output) noexcept {
    return common::guard_boundary(LeakError::Internal,
                                  [&] { return parse_commit_records(standard_output); });
}

LeakExpected<std::vector<Commit>> list_published_commit_messages(
    std::string_view repository_path, const PublishedCommitsConfig& config) noexcept {
    return common::guard_boundary(LeakError::Internal, [&]() -> LeakExpected<std::vector<Commit>> {
        // `git log -z` は 1 コミットを 1 レコードとして NUL で区切る (引数に NUL を入れられないので
        // --format には埋めない)。
        std::vector<std::string> arguments = {"log", "-z", "--remotes=" + config.remote,
                                              "--format=%H%n%B"};
        if (config.limit > 0) arguments.push_back("--max-count=" + std::to_string(config.limit));
        const CommandOptions options{.working_directory = std::string(repository_path),
                                     .timeout = kGitLogTimeout};
        LeakExpected<std::string> standard_output =
            config.command_runner ? config.command_runner("git", arguments, options)
                                  : run_command("git", arguments, options);
        if (!standard_output) return Unexpected(std::move(standard_output).error());
        return parse_commit_records(*standard_output);
    });
}

LeakExpected<std::vector<CommitFinding>> scan_commit_messages(
    std::span<const Commit> commits, std::span<const Keyword> keywords) noexcept {
    return common::guard_boundary(
        LeakError::Internal, [&]() -> LeakExpected<std::vector<CommitFinding>> {
            const LeakExpected<TextScanner> scanner = TextScanner::create(keywords);
            if (!scanner) return Unexpected(scanner.error());
            std::vector<CommitFinding> findings;
            for (const Commit& commit : commits) {
                LeakExpected<std::vector<Finding>> hits =
                    scanner->scan("commit/" + commit.commit, commit.message);
                if (!hits) return Unexpected(std::move(hits).error());
                std::vector<std::string> keyword_ids;
                for (Finding& hit : *hits)
                    std::ranges::move(hit.keyword_ids, std::back_inserter(keyword_ids));
                if (keyword_ids.empty()) continue;
                // 重複を除いて、Array.prototype.sort の既定の順 (UTF-16 の単位) に並べる。
                std::ranges::sort(keyword_ids, common::utf16_less);
                const auto duplicates = std::ranges::unique(keyword_ids);
                keyword_ids.erase(duplicates.begin(), duplicates.end());
                findings.push_back(
                    CommitFinding{.commit = commit.commit, .keyword_ids = std::move(keyword_ids)});
            }
            return findings;
        });
}

} // namespace aiformat::leak
