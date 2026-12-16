#include "aiformat/leak/error.h"

#include <string>
#include <utility>

namespace aiformat::leak {

std::string_view to_string(LeakError error) noexcept {
    switch (error) {
        case LeakError::InvalidKeywordConfig: return "invalid keyword configuration";
        case LeakError::CannotReadKeywordConfig: return "cannot read keyword configuration";
        case LeakError::InvalidCategories: return "invalid categories";
        case LeakError::InvalidWorkspaceRoots: return "invalid workspace roots";
        case LeakError::InvalidGitLog: return "invalid git log output";
        case LeakError::InvalidRepositoryInventory: return "invalid repository inventory";
        case LeakError::InvalidArgument: return "invalid argument";
        case LeakError::CommandStartFailed: return "command start failed";
        case LeakError::CommandTimedOut: return "command timed out";
        case LeakError::CommandFailed: return "command failed";
        case LeakError::ScanFailed: return "scan failed";
        case LeakError::WorkspaceReadFailed: return "workspace read failed";
        case LeakError::Internal: return "internal failure";
    }
    return "unknown failure";
}

common::Unexpected<LeakFailure> make_failure(LeakError code, std::string message) {
    return common::Unexpected(LeakFailure{.code = code, .message = std::move(message)});
}

} // namespace aiformat::leak
