#include "aiformat/common/boundary.h"
#include "aiformat/common/process.h"
#include "unique_handle.h"
#include "wide_string.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <limits>
#include <string>
#include <thread>
#include <utility>
#include <vector>

// Windows の実装 (CreateProcessW)。shell (cmd.exe) を介さず、引数は 1
// つずつ引用してコマンドラインにする。 この環境 (Linux) ではビルドも実行もしていない。Windows
// でビルドしたときに最初に確かめること。

namespace aiformat::common {

namespace {

using Clock = std::chrono::steady_clock;

constexpr DWORD kWaitSliceMilliseconds = 50;
constexpr UINT kTerminatedExitCode = 1;

struct HandleTraits {
    using Handle = HANDLE;
    static Handle invalid() noexcept { return nullptr; }
    static void close(Handle handle) noexcept { static_cast<void>(CloseHandle(handle)); }
};
using UniqueWinHandle = detail::UniqueHandle<HandleTraits>;

// CreateFileW だけは失敗を INVALID_HANDLE_VALUE で返す。nullptr にそろえて持つ。
[[nodiscard]] UniqueWinHandle adopt_file_handle(HANDLE handle) noexcept {
    return UniqueWinHandle(handle == INVALID_HANDLE_VALUE ? nullptr : handle);
}

[[nodiscard]] std::string windows_error_message(DWORD error_code) {
    return "Windows error " + std::to_string(error_code) + ".";
}

// MSVC の C ランタイム (と CommandLineToArgvW) が argv に戻す規則に合わせて、引数 1 つを引用する。
void append_quoted_argument(std::wstring& command_line, std::wstring_view argument) {
    if (!argument.empty() && argument.find_first_of(L" \t\n\v\"") == std::wstring_view::npos) {
        command_line.append(argument);
        return;
    }
    command_line.push_back(L'"');
    std::size_t backslashes = 0;
    for (const wchar_t character : argument) {
        if (character == L'\\') {
            ++backslashes;
            continue;
        }
        // 引用符の前のバックスラッシュは 2 倍にし、引用符そのものもエスケープする。
        command_line.append(character == L'"' ? backslashes * 2 + 1 : backslashes, L'\\');
        backslashes = 0;
        command_line.push_back(character);
    }
    // 閉じる引用符の前のバックスラッシュも 2 倍にする。
    command_line.append(backslashes * 2, L'\\');
    command_line.push_back(L'"');
}

struct Pipe {
    UniqueWinHandle read_end;
    UniqueWinHandle write_end;
};

[[nodiscard]] CommonExpected<Pipe> make_pipe() {
    SECURITY_ATTRIBUTES attributes{};
    attributes.nLength = sizeof(attributes);
    attributes.bInheritHandle = TRUE;
    HANDLE read_handle = nullptr;
    HANDLE write_handle = nullptr;
    if (CreatePipe(&read_handle, &write_handle, &attributes, 0) == 0) {
        return make_failure(CommonError::ProcessStartFailed, windows_error_message(GetLastError()));
    }
    Pipe result{.read_end = UniqueWinHandle(read_handle),
                .write_end = UniqueWinHandle(write_handle)};
    // 読み取り側は親だけが使う。子へ継承させない。
    if (SetHandleInformation(result.read_end.get(), HANDLE_FLAG_INHERIT, 0) == 0) {
        return make_failure(CommonError::ProcessStartFailed, windows_error_message(GetLastError()));
    }
    return result;
}

// 子へ継承させるハンドルを 3 つ (stdin / stdout / stderr) に限るための属性リスト。
class HandleListAttribute {
public:
    explicit HandleListAttribute(std::array<HANDLE, 3> handles) : handles_(handles) {
        SIZE_T size = 0;
        static_cast<void>(InitializeProcThreadAttributeList(nullptr, 1, 0, &size));
        if (size == 0) return;
        storage_.resize(size);
        // Win32 API は、呼び出し側が確保した不透明なバイト列を属性リストとして扱う。
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): Win32 の属性リスト (§C2.5)
        auto* list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage_.data());
        if (InitializeProcThreadAttributeList(list, 1, 0, &size) == 0) return;
        initialized_ = true;
        ready_ =
            UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles_.data(),
                                      handles_.size() * sizeof(HANDLE), nullptr, nullptr) != 0;
    }
    HandleListAttribute(const HandleListAttribute&) = delete;
    HandleListAttribute& operator=(const HandleListAttribute&) = delete;
    HandleListAttribute(HandleListAttribute&&) = delete;
    HandleListAttribute& operator=(HandleListAttribute&&) = delete;
    ~HandleListAttribute() {
        if (initialized_) DeleteProcThreadAttributeList(get());
    }

    [[nodiscard]] bool ready() const noexcept { return ready_; }
    [[nodiscard]] LPPROC_THREAD_ATTRIBUTE_LIST get() noexcept {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): Win32 の属性リスト (§C2.5)
        return reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage_.data());
    }

private:
    std::array<HANDLE, 3> handles_;
    std::vector<unsigned char> storage_;
    bool initialized_ = false;
    bool ready_ = false;
};

// 1 本のパイプを EOF まで読む。別スレッドで動く。
struct PipeReader {
    std::string output;
    std::atomic<bool> done{false};
    std::atomic<bool> limit_exceeded{false};
    std::atomic<bool> failed{false};
};

void read_pipe(HANDLE pipe, std::size_t max_output_bytes, PipeReader& reader) noexcept {
    // スレッドの入口は例外の境界。確保の失敗などを failed に変える (§C5.3)。
    try {
        std::array<char, 65536> chunk{};
        while (true) {
            DWORD read_count = 0;
            if (ReadFile(pipe, chunk.data(), static_cast<DWORD>(chunk.size()), &read_count,
                         nullptr) == 0) {
                // 書き込み側がすべて閉じると ERROR_BROKEN_PIPE になる。これが EOF。
                if (GetLastError() != ERROR_BROKEN_PIPE) reader.failed.store(true);
                break;
            }
            if (read_count == 0) break;
            const std::size_t read_size = read_count;
            if (read_size > max_output_bytes ||
                reader.output.size() > max_output_bytes - read_size) {
                reader.limit_exceeded.store(true);
                break;
            }
            reader.output.append(chunk.data(), read_size);
        }
    } catch (...) {
        reader.failed.store(true);
    }
    reader.done.store(true);
}

[[nodiscard]] DWORD wait_slice(Clock::time_point deadline) noexcept {
    const auto remaining =
        std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
    if (remaining <= 0) return 0;
    return static_cast<DWORD>(
        std::min<std::chrono::milliseconds::rep>(remaining, kWaitSliceMilliseconds));
}

[[nodiscard]] bool has_nul(std::string_view text) noexcept {
    return text.find('\0') != std::string_view::npos;
}

[[nodiscard]] CommonExpected<ProcessResult> run_process_checked(
    std::string_view program, std::span<const std::string> arguments,
    const ProcessOptions& options) {
    if (program.empty() || has_nul(program)) {
        return make_failure(CommonError::InvalidArgument, "Program name is empty or contains NUL.");
    }
    if (options.working_directory.empty() || has_nul(options.working_directory)) {
        return make_failure(CommonError::InvalidArgument,
                            "Working directory is empty or contains NUL.");
    }
    if (std::ranges::any_of(arguments, has_nul)) {
        return make_failure(CommonError::InvalidArgument, "Argument contains NUL.");
    }

    // lpApplicationName を渡さないので、先頭の語を PATH から探す (.exe だけ。.cmd / .bat
    // は起動しない)。
    std::wstring command_line;
    append_quoted_argument(command_line, detail::widen(program));
    for (const std::string& argument : arguments) {
        command_line.push_back(L' ');
        append_quoted_argument(command_line, detail::widen(argument));
    }
    const std::wstring working_directory = detail::widen(options.working_directory);

    SECURITY_ATTRIBUTES inheritable{};
    inheritable.nLength = sizeof(inheritable);
    inheritable.bInheritHandle = TRUE;
    UniqueWinHandle null_input =
        adopt_file_handle(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                      &inheritable, OPEN_EXISTING, 0, nullptr));
    if (!null_input.valid()) {
        return make_failure(CommonError::ProcessStartFailed, windows_error_message(GetLastError()));
    }
    CommonExpected<Pipe> output_pipe = make_pipe();
    if (!output_pipe) return Unexpected(std::move(output_pipe).error());
    CommonExpected<Pipe> error_pipe = make_pipe();
    if (!error_pipe) return Unexpected(std::move(error_pipe).error());

    HandleListAttribute handle_list(
        {null_input.get(), output_pipe->write_end.get(), error_pipe->write_end.get()});
    if (!handle_list.ready())
        return make_failure(CommonError::ProcessStartFailed, "Cannot prepare the child process.");

    // 子と、子が起動したプロセスを 1
    // つのジョブに入れる。ジョブを閉じると全部止まるので、孫が残らない。
    const UniqueWinHandle job(CreateJobObjectW(nullptr, nullptr));
    if (!job.valid())
        return make_failure(CommonError::ProcessStartFailed, windows_error_message(GetLastError()));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits,
                                sizeof(limits)) == 0) {
        return make_failure(CommonError::ProcessStartFailed, windows_error_message(GetLastError()));
    }

    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = null_input.get();
    startup.StartupInfo.hStdOutput = output_pipe->write_end.get();
    startup.StartupInfo.hStdError = error_pipe->write_end.get();
    startup.lpAttributeList = handle_list.get();
    PROCESS_INFORMATION information{};
    // ジョブに入れる前に動き出さないように、止めた状態で作る。
    if (CreateProcessW(nullptr, command_line.data(), nullptr, nullptr, TRUE,
                       CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT, nullptr,
                       working_directory.c_str(), &startup.StartupInfo, &information) == 0) {
        return make_failure(CommonError::ProcessStartFailed, windows_error_message(GetLastError()));
    }
    const UniqueWinHandle process(information.hProcess);
    const UniqueWinHandle main_thread(information.hThread);
    if (AssignProcessToJobObject(job.get(), process.get()) == 0 ||
        ResumeThread(main_thread.get()) == static_cast<DWORD>(-1)) {
        const DWORD error_code = GetLastError();
        static_cast<void>(TerminateProcess(process.get(), kTerminatedExitCode));
        static_cast<void>(WaitForSingleObject(process.get(), INFINITE));
        return make_failure(CommonError::ProcessStartFailed, windows_error_message(error_code));
    }

    // 書き込み側を親が持ったままだと、子が終わっても読み取りが EOF にならない。
    output_pipe->write_end.reset();
    error_pipe->write_end.reset();
    null_input.reset();

    PipeReader output_reader;
    PipeReader error_reader;
    // jthread のデストラクタが join する。ジョブを止めればパイプが閉じ、読み取りは必ず終わる。
    std::jthread output_thread(read_pipe, output_pipe->read_end.get(), options.max_output_bytes,
                               std::ref(output_reader));
    std::jthread error_thread(read_pipe, error_pipe->read_end.get(), options.max_output_bytes,
                              std::ref(error_reader));

    const Clock::time_point deadline = Clock::now() + options.timeout;
    const auto stop_job = [&]() noexcept {
        static_cast<void>(TerminateJobObject(job.get(), kTerminatedExitCode));
        static_cast<void>(WaitForSingleObject(process.get(), INFINITE));
    };

    bool exited = false;
    while (!exited || !output_reader.done.load() || !error_reader.done.load()) {
        if (output_reader.limit_exceeded.load() || error_reader.limit_exceeded.load()) {
            stop_job();
            return make_failure(CommonError::ProcessOutputLimitExceeded, "Output is too large.");
        }
        if (Clock::now() >= deadline) {
            stop_job();
            return make_failure(CommonError::ProcessTimedOut, "Timed out.");
        }
        if (!exited) {
            const DWORD waited = WaitForSingleObject(process.get(), wait_slice(deadline));
            if (waited == WAIT_OBJECT_0) {
                exited = true;
            } else if (waited != WAIT_TIMEOUT) {
                stop_job();
                return make_failure(CommonError::ProcessIoFailed,
                                    windows_error_message(GetLastError()));
            }
        } else {
            // 子は終わったが、パイプがまだ閉じていない (孫が持っている)。閉じるのを短い間隔で待つ。
            Sleep(std::min<DWORD>(wait_slice(deadline), 10));
        }
    }
    output_thread.join();
    error_thread.join();
    if (output_reader.failed.load() || error_reader.failed.load()) {
        return make_failure(CommonError::ProcessIoFailed, "Cannot read the output.");
    }

    DWORD exit_code = 0;
    if (GetExitCodeProcess(process.get(), &exit_code) == 0) {
        return make_failure(CommonError::ProcessIoFailed, windows_error_message(GetLastError()));
    }
    // 例外コード (0xC0000005 など) で落ちた場合は、終了コードではなく異常終了として返す。
    if (exit_code > static_cast<DWORD>(std::numeric_limits<int>::max())) {
        return make_failure(CommonError::ProcessTerminated,
                            "Terminated with status " + std::to_string(exit_code) + ".");
    }
    ProcessResult result;
    result.exit_code = static_cast<int>(exit_code);
    result.standard_output = std::move(output_reader.output);
    result.standard_error = std::move(error_reader.output);
    return result;
}

} // namespace

CommonExpected<ProcessResult> run_process(std::string_view program,
                                          std::span<const std::string> arguments,
                                          const ProcessOptions& options) noexcept {
    return guard_boundary(CommonError::Internal, [&]() -> CommonExpected<ProcessResult> {
        return run_process_checked(program, arguments, options);
    });
}

} // namespace aiformat::common
