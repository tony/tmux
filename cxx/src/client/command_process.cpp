#include "client/command_process.hpp"

#include "client/server_startup.hpp"
#include "connection/stock_command_transport.hpp"
#include "platform/posix/errno_error.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <poll.h>
#include <sys/signalfd.h>
#include <unistd.h>

namespace tmux_cxx {
namespace {
using Clock = std::chrono::steady_clock; ///< One absolute deadline for captured output delivery.
constexpr auto output_timeout = std::chrono::milliseconds(900); ///< Bounded diagnostic drain.

/** @brief Restore borrowed output flags before restoring signal delivery after a bounded command.
 */
class CommandOutput {
  public:
    /** @brief Borrow the invoking process's stdout and stderr without taking close ownership. */
    explicit CommandOutput(const ClientProcessOptions &options)
        : descriptors_{options.output_descriptor, options.error_descriptor} {}
    /** @brief Restore every changed flag and signal mask during failure unwinding. */
    ~CommandOutput() { restore_state(); }
    /** @brief Prevent duplicating output and signal restoration duties. */
    CommandOutput(const CommandOutput &) = delete;
    /** @brief Prevent replacing an active restoration obligation. */
    CommandOutput &operator=(const CommandOutput &) = delete;
    /** @brief Validate and save flags before startup can create server state. */
    Result<void> capture() {
        for (std::size_t index = 0; index < descriptors_.size(); ++index) {
            flags_[index] = ::fcntl(descriptors_[index], F_GETFL);
            if (flags_[index] < 0)
                return std::unexpected(posix::errno_error("inspect command output"));
        }
        return {};
    }
    /** @brief Enable bounded writes after the command completes, retaining pending SIGPIPE state.
     */
    Result<void> prepare() {
        sigset_t pending, selected, blocked;
        if (::sigpending(&pending) < 0)
            return std::unexpected(posix::errno_error("inspect command signals"));
        pipe_was_pending_ = ::sigismember(&pending, SIGPIPE) == 1;
        ::sigemptyset(&selected);
        for (const int signal : {SIGHUP, SIGINT, SIGQUIT, SIGTERM})
            ::sigaddset(&selected, signal);
        blocked = selected;
        ::sigaddset(&blocked, SIGPIPE);
        if (::sigprocmask(SIG_BLOCK, &blocked, &previous_) < 0)
            return std::unexpected(posix::errno_error("block command output signals"));
        active_ = true;
        signals_.reset(::signalfd(-1, &selected, SFD_CLOEXEC | SFD_NONBLOCK));
        if (signals_.get() < 0)
            return std::unexpected(posix::errno_error("create command signal descriptor"));
        for (std::size_t index = 0; index < descriptors_.size(); ++index) {
            if (::fcntl(descriptors_[index], F_SETFL, flags_[index] | O_NONBLOCK) < 0)
                return std::unexpected(posix::errno_error("prepare command output"));
        }
        return {};
    }
    /** @brief Deliver one captured stream without extending the shared output deadline. */
    Result<void> write(bool standard_error, std::span<const std::uint8_t> bytes,
                       Clock::time_point deadline) const {
        const auto descriptor = descriptors_[standard_error ? 1U : 0U];
        std::size_t offset = 0;
        while (offset < bytes.size()) {
            const auto remaining =
                std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count();
            if (remaining <= 0)
                return std::unexpected(
                    TmuxError{TmuxErrorCode::timeout, "command output delivery timed out"});
            std::array<pollfd, 2> readiness{
                {{descriptor, POLLOUT, 0}, {signals_.get(), POLLIN, 0}}};
            const auto ready =
                ::poll(readiness.data(), readiness.size(), static_cast<int>(remaining));
            if (ready < 0 && errno == EINTR)
                continue;
            if (ready < 0)
                return std::unexpected(posix::errno_error("poll command output"));
            if (ready == 0)
                return std::unexpected(
                    TmuxError{TmuxErrorCode::timeout, "command output delivery timed out"});
            if (readiness[1].revents != 0) {
                signalfd_siginfo signal{};
                if (::read(signals_.get(), &signal, sizeof(signal)) == sizeof(signal))
                    return std::unexpected(
                        TmuxError{TmuxErrorCode::cancelled, "command output delivery cancelled"});
            }
            if ((readiness[0].revents & (POLLERR | POLLHUP | POLLNVAL)) != 0)
                return std::unexpected(
                    TmuxError{TmuxErrorCode::closed, "command output destination closed"});
            if ((readiness[0].revents & POLLOUT) == 0)
                continue;
            const auto amount = std::min<std::size_t>(bytes.size() - offset, 64 * 1024);
            const auto written = ::write(descriptor, bytes.data() + offset, amount);
            if (written < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK))
                continue;
            if (written <= 0)
                return std::unexpected(posix::errno_error("write command output"));
            offset += static_cast<std::size_t>(written);
        }
        return {};
    }
    /** @brief Restore output and signal state while reporting the first cleanup failure. */
    Result<void> restore() {
        const auto failure = restore_state();
        if (failure != 0)
            return std::unexpected(
                TmuxError{TmuxErrorCode::io,
                          std::string("restore command output: ") + std::strerror(failure)});
        return {};
    }

  private:
    /** @brief Attempt all cleanup steps without allocation or an exception escaping destruction. */
    int restore_state() noexcept {
        if (!active_)
            return 0;
        int failure = 0;
        for (std::size_t index = 0; index < descriptors_.size(); ++index) {
            if (::fcntl(descriptors_[index], F_SETFL, flags_[index]) < 0 && failure == 0)
                failure = errno;
        }
        signals_.reset();
        if (!pipe_was_pending_) {
            sigset_t pipe;
            ::sigemptyset(&pipe);
            ::sigaddset(&pipe, SIGPIPE);
            const timespec immediate{};
            ::sigtimedwait(&pipe, nullptr, &immediate);
        }
        if (::sigprocmask(SIG_SETMASK, &previous_, nullptr) < 0 && failure == 0)
            failure = errno;
        active_ = false;
        return failure;
    }
    std::array<int, 2> descriptors_; ///< Borrowed standard-output and diagnostic destinations.
    std::array<int, 2>
        flags_{};            ///< Original open-file status flags captured before server effects.
    posix::OwnedFd signals_; ///< Termination readiness used only during diagnostic delivery.
    sigset_t previous_{};    ///< Process signal mask restored after borrowed output flags.
    bool pipe_was_pending_ = false; ///< Preserve SIGPIPE already pending before output preparation.
    bool active_ = false;           ///< Flags and signal delivery may need restoration.
};
} // namespace

Result<int> run_command_process(const ClientProcessOptions &options,
                                std::span<const std::string> command) {
    CommandOutput output(options);
    if (auto captured = output.capture(); !captured)
        return std::unexpected(captured.error());
    std::error_code directory_error;
    const auto directory = std::filesystem::current_path(directory_error).string();
    if (directory_error)
        return std::unexpected(
            TmuxError{TmuxErrorCode::io, "cannot read command working directory"});
    /** @brief Connect or launch only after identification and command encoding validate. */
    auto open_socket = [&options](Clock::time_point deadline) {
        return connect_or_start_server(options.endpoint, options.start_policy, deadline);
    };
    auto completed = connection::exchange_stock_command(options.profile, directory, command,
                                                        std::move(open_socket));
    if (!completed)
        return std::unexpected(completed.error());
    if (auto prepared = output.prepare(); !prepared)
        return std::unexpected(prepared.error());
    const auto deadline = Clock::now() + output_timeout;
    auto delivered = output.write(false, completed->standard_output, deadline);
    if (delivered)
        delivered = output.write(true, completed->standard_error, deadline);
    if (delivered && !completed->exit_message.empty()) {
        protocol::Bytes reason(completed->exit_message.begin(), completed->exit_message.end());
        reason.push_back('\n');
        delivered = output.write(true, reason, deadline);
    }
    if (auto restored = output.restore(); !restored)
        return std::unexpected(restored.error());
    if (!delivered)
        return std::unexpected(delivered.error());
    return completed->exit_status;
}
} // namespace tmux_cxx
