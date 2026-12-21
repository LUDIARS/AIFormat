#include "aiformat/common/arguments.h"
#include "aiformat/common/boundary.h"
#include "aiformat/common/error.h"
#include "aiformat/common/process.h"
#include "aiformat/stub/scanner.h"

#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace {
namespace common = aiformat::common;

common::CommonExpected<std::string> git(const std::vector<std::string>& arguments,
                                        const char* failure) {
    auto result =
        common::run_process("git", arguments, common::ProcessOptions{.working_directory = "."});
    if (!result) return common::Unexpected(result.error());
    if (result->exit_code != 0)
        return common::make_failure(common::CommonError::ProcessTerminated, failure);
    return std::move(result->standard_output);
}

common::CommonExpected<int> run(const std::vector<std::string>& args) {
    std::string base = "HEAD";
    if (!args.empty()) {
        if (args.size() != 2 || args.front() != "--base" || args.back().empty() ||
            args.back().starts_with('-')) {
            return common::make_failure(common::CommonError::InvalidArgument,
                                        "Usage: aiformat-stub-scan [--base <commit>]");
        }
        base = args.back();
    }
    auto revision = git({"rev-parse", "--verify", "--end-of-options", base + "^{commit}"},
                        "Cannot resolve base commit in this repository.");
    if (!revision) return common::Unexpected(revision.error());
    if (revision->ends_with('\n')) revision->pop_back();
    const auto patch =
        git({"-c", "core.quotePath=false", "diff", "--no-ext-diff", "--no-textconv", "--no-color",
             "--no-relative", "--no-prefix", "--find-renames", "--ignore-submodules=all",
             "--unified=0", "--output-indicator-new=>", *revision, "--"},
            "Cannot read git diff.");
    if (!patch) return common::Unexpected(patch.error());
    const auto findings = aiformat::stub::scan_patch(*patch);
    if (!findings) return common::Unexpected(findings.error());
    for (const auto& finding : *findings) {
        const auto text =
            finding.path + ":" + std::to_string(finding.line) + ": " + finding.kind + "\n";
        if (std::fwrite(text.data(), 1, text.size(), stdout) != text.size()) {
            return common::make_failure(common::CommonError::FileWriteFailed);
        }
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
    if (!result) {
        std::fprintf(stderr, "aiformat-stub-scan: %s\n", result.error().message.c_str());
        return 2;
    }
    return *result;
}
