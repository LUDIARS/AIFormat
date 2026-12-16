#pragma once

#include "aiformat/common/error.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// aiformat-public-leak-audit の引数。移行元: scripts/github-public-leak-audit.mjs の
// parseArguments。

namespace aiformat::public_leak_audit {

// 使い方 (--help の出力)。末尾に改行は無い。
inline constexpr std::string_view kUsage =
    "Usage:\n"
    "  aiformat-public-leak-audit --org <organization> [--org <organization> ...]\n"
    "    --workspace <path> [--target-org <organization> ...]\n"
    "    [--keywords-file <path>] [--json] [--output <path>] [--verbose]\n"
    "\n"
    "Scope:\n"
    "  Git-tracked files in repositories that already exist directly under the local\n"
    "  workspace. GitHub is queried only for repository metadata and visibility.\n"
    "  No repository is cloned or downloaded. Private-repository findings are counted\n"
    "  and ignored; only public-repository findings fail the gate.\n"
    "  History, issues, pull requests, releases, and wikis are not scanned.";

struct Options {
    std::vector<std::string> organizations{}; // --org (重複を除き、書かれた順)
    // --target-org (重複を除き、書かれた順)。書かれなければ organizations と同じ。
    std::vector<std::string> target_organizations{};
    std::optional<std::string> keywords_file{};  // --keywords-file (絶対パスにしたもの)
    std::optional<std::string> output_path{};    // --output (絶対パスにしたもの)
    std::optional<std::string> workspace_path{}; // --workspace (絶対パスにしたもの)
    bool json = false;
    bool verbose = false;
    bool help = false;
};

// 引数 (argv[0] を除く) を読み、必須の引数とパスがあることまで確かめる。
// 失敗の文言は Node 版と同じで、パスを含まない。
[[nodiscard]] common::CommonExpected<Options> parse_arguments(
    std::span<const std::string> arguments) noexcept;

} // namespace aiformat::public_leak_audit
