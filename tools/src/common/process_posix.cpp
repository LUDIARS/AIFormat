#include "aiformat/common/boundary.h"
#include "aiformat/common/process.h"
#include "unique_handle.h"

#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <signal.h>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

// POSIX の実装 (posix_spawnp)。shell を介さず、引数は argv の配列のまま子プロセスへ渡す。

extern "C" {
// 親の環境変数。POSIX が定める大域変数で、<unistd.h> が宣言しない処理系がある。
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): POSIX の宣言 (§C6.7)
extern char** environ;
}

namespace aiformat::common {

namespace {

using Clock = std::chrono::steady_clock;

constexpr std::chrono::milliseconds kTerminateGrace{2000};
constexpr std::chrono::milliseconds kExitPollInterval{10};
constexpr int kMaxPollMilliseconds = 1000;

struct FileDescriptorTraits {
    using Handle = int;
    static Handle invalid() noexcept { return -1; }
    static void close(Handle handle) noexcept { static_cast<void>(::close(handle)); }
};
using UniqueFd = detail::UniqueHandle<FileDescriptorTraits>;

struct Pipe {
    UniqueFd read_end;
    UniqueFd write_end;
};

[[nodiscard]] std::string errno_message(int error_number) {
    return std::generic_category().message(error_number);
}

[[nodiscard]] bool set_close_on_exec(int descriptor) noexcept {
    const int flags = ::fcntl(descriptor, F_GETFD);
    return flags != -1 && ::fcntl(descriptor, F_SETFD, flags | FD_CLOEXEC) != -1;
}

[[nodiscard]] bool set_non_blocking(int descriptor) noexcept {
    const int flags = ::fcntl(descriptor, F_GETFL);
    return flags != -1 && ::fcntl(descriptor, F_SETFL, flags | O_NONBLOCK) != -1;
}

[[nodiscard]] CommonExpected<Pipe> make_pipe() {
    std::array<int, 2> descriptors{-1, -1};
    if (::pipe(descriptors.data()) != 0) {
        return make_failure(CommonError::ProcessStartFailed, errno_message(errno));
    }
    Pipe result{.read_end = UniqueFd(descriptors[0]), .write_end = UniqueFd(descriptors[1])};
    // 子プロセスには dup2 した 1 と 2 だけを渡す。元の記述子は exec で閉じる。
    if (!set_close_on_exec(result.read_end.get()) || !set_close_on_exec(result.write_end.get()) ||
        !set_non_blocking(result.read_end.get())) {
        return make_failure(CommonError::ProcessStartFailed, errno_message(errno));
    }
    return result;
}

// posix_spawn_file_actions_t の初期化と破棄を対にする。
class SpawnFileActions {
public:
    SpawnFileActions() noexcept : initialized_(::posix_spawn_file_actions_init(&actions_) == 0) {}
    SpawnFileActions(const SpawnFileActions&) = delete;
    SpawnFileActions& operator=(const SpawnFileActions&) = delete;
    SpawnFileActions(SpawnFileActions&&) = delete;
    SpawnFileActions& operator=(SpawnFileActions&&) = delete;
    ~SpawnFileActions() {
        if (initialized_) static_cast<void>(::posix_spawn_file_actions_destroy(&actions_));
    }

    [[nodiscard]] bool initialized() const noexcept { return initialized_; }
    [[nodiscard]] posix_spawn_file_actions_t* get() noexcept { return &actions_; }

private:
    posix_spawn_file_actions_t actions_{};
    bool initialized_ = false;
};

// 起動した子プロセスを必ず回収する (途中で例外が出ても、止めて waitpid するまで戻らない)。
class ChildProcess {
public:
    explicit ChildProcess(pid_t pid) noexcept : pid_(pid) {}
    ChildProcess(const ChildProcess&) = delete;
    ChildProcess& operator=(const ChildProcess&) = delete;
    ChildProcess(ChildProcess&&) = delete;
    ChildProcess& operator=(ChildProcess&&) = delete;
    ~ChildProcess() {
        if (!reaped_) kill_and_reap();
    }

    // 終了していれば true を返し、status に waitpid の結果を入れる。
    [[nodiscard]] bool try_reap(int& status) noexcept {
        if (reaped_) {
            status = status_;
            return true;
        }
        pid_t waited = 0;
        do {
            waited = ::waitpid(pid_, &status_, WNOHANG);
        } while (waited == -1 && errno == EINTR);
        if (waited == pid_ || waited == -1) {
            // -1 (ECHILD など) はこれ以上待てないので、回収済みとして扱う。
            if (waited == -1) status_ = -1;
            reaped_ = true;
            status = status_;
            return true;
        }
        return false;
    }

    // SIGTERM を送り、猶予のあいだに終わらなければ SIGKILL で止めてから回収する。
    void terminate_and_reap() noexcept {
        if (reaped_) return;
        static_cast<void>(::kill(pid_, SIGTERM));
        const Clock::time_point grace_end = Clock::now() + kTerminateGrace;
        int status = 0;
        while (Clock::now() < grace_end) {
            if (try_reap(status)) return;
            static_cast<void>(::poll(nullptr, 0, static_cast<int>(kExitPollInterval.count())));
        }
        kill_and_reap();
    }

private:
    void kill_and_reap() noexcept {
        if (reaped_) return;
        static_cast<void>(::kill(pid_, SIGKILL));
        pid_t waited = 0;
        do {
            waited = ::waitpid(pid_, &status_, 0);
        } while (waited == -1 && errno == EINTR);
        if (waited == -1) status_ = -1;
        reaped_ = true;
    }

    pid_t pid_;
    int status_ = 0;
    bool reaped_ = false;
};

enum class DrainResult : std::uint8_t { Open, Closed, LimitExceeded, Failed };

// 読めるだけ読んで output に足す。
[[nodiscard]] DrainResult drain(int descriptor, std::string& output, std::size_t max_output_bytes) {
    std::array<char, 65536> chunk{};
    while (true) {
        const ssize_t read_count = ::read(descriptor, chunk.data(), chunk.size());
        if (read_count > 0) {
            const auto read_size = static_cast<std::size_t>(read_count);
            if (read_size > max_output_bytes || output.size() > max_output_bytes - read_size) {
                return DrainResult::LimitExceeded;
            }
            output.append(chunk.data(), read_size);
            continue;
        }
        if (read_count == 0) return DrainResult::Closed;
        if (errno == EINTR) continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK) return DrainResult::Open;
        return DrainResult::Failed;
    }
}

[[nodiscard]] int poll_timeout(Clock::time_point deadline) noexcept {
    const auto remaining =
        std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
    if (remaining <= 0) return 0;
    return static_cast<int>(
        std::min<std::chrono::milliseconds::rep>(remaining, kMaxPollMilliseconds));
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

    // posix_spawnp は書き換え可能な char* の配列を取るので、引数を複製して持つ。
    std::vector<std::string> argument_storage;
    argument_storage.reserve(arguments.size() + 1);
    argument_storage.emplace_back(program);
    argument_storage.insert(argument_storage.end(), arguments.begin(), arguments.end());
    std::vector<char*> argument_pointers;
    argument_pointers.reserve(argument_storage.size() + 1);
    for (std::string& argument : argument_storage) argument_pointers.push_back(argument.data());
    argument_pointers.push_back(nullptr);

    CommonExpected<Pipe> output_pipe = make_pipe();
    if (!output_pipe) return Unexpected(std::move(output_pipe).error());
    CommonExpected<Pipe> error_pipe = make_pipe();
    if (!error_pipe) return Unexpected(std::move(error_pipe).error());

    SpawnFileActions actions;
    if (!actions.initialized())
        return make_failure(CommonError::ProcessStartFailed, "Cannot prepare the child process.");
    const bool prepared = ::posix_spawn_file_actions_addopen(actions.get(), STDIN_FILENO,
                                                             "/dev/null", O_RDONLY, 0) == 0 &&
                          ::posix_spawn_file_actions_adddup2(
                              actions.get(), output_pipe->write_end.get(), STDOUT_FILENO) == 0 &&
                          ::posix_spawn_file_actions_adddup2(
                              actions.get(), error_pipe->write_end.get(), STDERR_FILENO) == 0 &&
                          ::posix_spawn_file_actions_addchdir_np(
                              actions.get(), options.working_directory.c_str()) == 0;
    if (!prepared)
        return make_failure(CommonError::ProcessStartFailed, "Cannot prepare the child process.");

    pid_t pid = -1;
    const std::string program_name(program);
    const int spawn_error = ::posix_spawnp(&pid, program_name.c_str(), actions.get(), nullptr,
                                           argument_pointers.data(), environ);
    if (spawn_error != 0)
        return make_failure(CommonError::ProcessStartFailed, errno_message(spawn_error));

    ChildProcess child(pid);
    // 書き込み側を親が持ったままだと、子が終わっても読み取りが EOF にならない。
    output_pipe->write_end.reset();
    error_pipe->write_end.reset();

    const Clock::time_point deadline = Clock::now() + options.timeout;
    ProcessResult result;
    bool output_open = true;
    bool error_open = true;
    int status = 0;
    bool exited = false;

    while (output_open || error_open || !exited) {
        if (Clock::now() >= deadline) {
            child.terminate_and_reap();
            return make_failure(CommonError::ProcessTimedOut, "Timed out.");
        }
        if (!output_open && !error_open) {
            // 出力は閉じたがまだ動いている。終了を短い間隔で待つ。
            exited = child.try_reap(status);
            if (!exited)
                static_cast<void>(::poll(nullptr, 0, static_cast<int>(kExitPollInterval.count())));
            continue;
        }

        std::array<pollfd, 2> descriptors{};
        nfds_t count = 0;
        if (output_open)
            descriptors.at(count++) =
                pollfd{.fd = output_pipe->read_end.get(), .events = POLLIN, .revents = 0};
        if (error_open)
            descriptors.at(count++) =
                pollfd{.fd = error_pipe->read_end.get(), .events = POLLIN, .revents = 0};
        const int ready = ::poll(descriptors.data(), count, poll_timeout(deadline));
        if (ready == -1 && errno != EINTR) {
            child.terminate_and_reap();
            return make_failure(CommonError::ProcessIoFailed, errno_message(errno));
        }

        for (bool* open : {&output_open, &error_open}) {
            if (!*open) continue;
            const bool is_output = open == &output_open;
            const int descriptor =
                is_output ? output_pipe->read_end.get() : error_pipe->read_end.get();
            std::string& buffer = is_output ? result.standard_output : result.standard_error;
            switch (drain(descriptor, buffer, options.max_output_bytes)) {
                case DrainResult::Open: break;
                case DrainResult::Closed: *open = false; break;
                case DrainResult::LimitExceeded:
                    child.terminate_and_reap();
                    return make_failure(CommonError::ProcessOutputLimitExceeded,
                                        "Output is too large.");
                case DrainResult::Failed:
                    child.terminate_and_reap();
                    return make_failure(CommonError::ProcessIoFailed, "Cannot read the output.");
            }
        }
        if (!exited) exited = child.try_reap(status);
    }

    if (status != -1 && WIFEXITED(status)) {
        result.exit_code = WEXITSTATUS(status);
        return result;
    }
    if (status != -1 && WIFSIGNALED(status)) {
        return make_failure(CommonError::ProcessTerminated,
                            "Terminated by signal " + std::to_string(WTERMSIG(status)) + ".");
    }
    return make_failure(CommonError::ProcessTerminated, "Terminated without an exit code.");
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
