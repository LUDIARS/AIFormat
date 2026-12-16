#include "aiformat/common/error.h"

#include <string>
#include <string_view>
#include <utility>

namespace aiformat::common {

std::string_view to_string(CommonError error) noexcept {
    switch (error) {
        case CommonError::InvalidArgument: return "invalid argument";
        case CommonError::FileNotFound: return "file not found";
        case CommonError::FileReadFailed: return "file read failed";
        case CommonError::FileTooLarge: return "file too large";
        case CommonError::FileWriteFailed: return "file write failed";
        case CommonError::InvalidJson: return "invalid JSON";
        case CommonError::InvalidText: return "invalid text";
        case CommonError::DigestFailed: return "digest failed";
        case CommonError::ProcessStartFailed: return "process start failed";
        case CommonError::ProcessTimedOut: return "process timed out";
        case CommonError::ProcessOutputLimitExceeded: return "process output limit exceeded";
        case CommonError::ProcessTerminated: return "process terminated abnormally";
        case CommonError::ProcessIoFailed: return "process I/O failed";
        case CommonError::Internal: return "internal failure";
    }
    return "unknown failure";
}

Unexpected<CommonFailure> make_failure(CommonError code) {
    return Unexpected(CommonFailure{.code = code, .message = std::string(to_string(code))});
}

Unexpected<CommonFailure> make_failure(CommonError code, std::string message) {
    return Unexpected(CommonFailure{.code = code, .message = std::move(message)});
}

} // namespace aiformat::common
