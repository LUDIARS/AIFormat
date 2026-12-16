#pragma once

#include "aiformat/common/error.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// aiformat-public-history-audit の引数。移行元: scripts/github-public-history-audit.mjs の
// parseArguments と assertOptions。

namespace aiformat::public_history_audit {

// 使い方 (--help の出力と、失敗の文言の後ろに出す)。末尾に改行は無い。
inline constexpr std::string_view kUsage =
    "Usage:\n"
    "  aiformat-public-history-audit --org <organization> [--org <organization> ...]\n"
    "    --workspace <path> --keywords-file <path>\n"
    "    [--json] [--output <path>] [--limit <count>] [--verbose]\n"
    "\n"
    "Scope:\n"
    "  Commit messages reachable from the remote refs of repositories that already\n"
    "  exist directly under the local workspace. GitHub is queried only for\n"
    "  repository visibility. No repository is cloned.\n"
    "\n"
    "  This complements aiformat-public-leak-audit, which scans tracked files but\n"
    "  not history. Deleting a file does not remove the commit message that named it.\n"
    "\n"
    "  Findings report redacted repository references, commit ids, and keyword ids;\n"
    "  keyword values and message text are never included.";

struct Options {
    std::vector<std::string> organizations{};    // --org (書かれた順。重複も残す)
    std::optional<std::string> keywords_file{};  // --keywords-file (絶対パスにしたもの)
    std::optional<std::string> workspace_path{}; // --workspace (絶対パスにしたもの)
    std::optional<std::string> output_path{};    // --output (絶対パスにしたもの)
    std::uint64_t limit = 0;                     // --limit (0 は全件)
    bool json = false;
    bool verbose = false;
    bool help = false;
};

// 引数 (argv[0] を除く) を読む。失敗の文言は Node 版と同じ ("--org requires a value."、
// "--limit must be a non-negative integer."、"Unknown argument: <引数>")。
[[nodiscard]] common::CommonExpected<Options> parse_arguments(
    std::span<const std::string> arguments) noexcept;

// 必須の引数と、パスがあることを確かめる。失敗の文言にパスを含めない。
[[nodiscard]] common::CommonExpected<void> check_options(const Options& options) noexcept;

} // namespace aiformat::public_history_audit
