#include "aiformat/common/arguments.h"
#include "aiformat/common/boundary.h"
#include "aiformat/common/process.h"
#include "aiformat/common/text.h"
#include "aiformat/stub_scan/scanner.h"

#include <cstdio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

namespace common = aiformat::common;

[[nodiscard]] common::CommonExpected<std::string> git(const std::vector<std::string>& args,
                                                      std::string_view failure) {
    auto result =
        common::run_process("git", args, common::ProcessOptions{.working_directory = "."});
    if (!result) return common::Unexpected(result.error());
    if (result->exit_code != 0)
        return common::make_failure(common::CommonError::ProcessIoFailed, std::string(failure));
    return std::move(result->standard_output);
}

[[nodiscard]] common::CommonExpected<int> run(const std::vector<std::string>& args) {
    if (!args.empty() && (args.size() != 2 || args.front() != "--base" || args.back().empty() ||
                          args.back().starts_with('-'))) {
        return common::make_failure(common::CommonError::InvalidArgument,
                                    "Usage: aiformat-stub-scan [--base <commit>]");
    }
    const std::string base = args.empty() ? "HEAD" : args.back();
    // diff には解決済みの ID だけを渡す。範囲指定やパスとの取り違えを防ぐ。
    const auto revision = git({"rev-parse", "--verify", "--end-of-options", base + "^{commit}"},
                              "Cannot resolve base commit. Check repository and revision.");
    if (!revision) return common::Unexpected(revision.error());
    const auto patch = git(
        {"-c", "core.quotePath=false", "-c", "diff.suppressBlankEmpty=false", "diff", "--no-color",
         "--no-prefix", "--no-relative", "--no-ext-diff", "--no-textconv", "--find-renames",
         "--submodule=short", "--unified=3", std::string(common::trim(*revision)), "--"},
        "Cannot read Git diff.");
    if (!patch) return common::Unexpected(patch.error());
    const auto findings = aiformat::stub_scan::scan(*patch);
    if (!findings) return common::Unexpected(findings.error());
    for (const auto& finding : *findings) {
        const auto record =
            finding.path + ":" + std::to_string(finding.line) + ": " + finding.kind + "\n";
        if (std::fwrite(record.data(), 1, record.size(), stdout) != record.size())
            return common::make_failure(common::CommonError::FileWriteFailed);
    }
    if (std::fflush(stdout) != 0) return common::make_failure(common::CommonError::FileWriteFailed);
    return findings->empty() ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    const auto result =
        common::guard_boundary(common::CommonError::Internal, [&]() -> common::CommonExpected<int> {
            const auto args = common::main_arguments(argc, argv);
            if (!args) return common::Unexpected(args.error());
            return run(*args);
        });
    if (result) return *result;
    std::fprintf(stderr, "Error: %s\n", result.error().message.c_str());
    return 2;
}
