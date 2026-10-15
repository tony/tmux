#include "client/client_process.hpp"

#include "client/terminfo.hpp"
#include "connection/stock_client_transport.hpp"
#include "platform/posix/errno_error.hpp"
#include "protocol/tmux/interactive_client_protocol.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fcntl.h>
#include <filesystem>
#include <langinfo.h>
#include <locale.h>
#include <optional>
#include <poll.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>

extern char **environ; ///< POSIX process environment copied before the attachment begins.

namespace tmux_cxx {
namespace {
using Clock = std::chrono::steady_clock; ///< Monotonic handshake and output-progress deadlines.
using protocol::tmux::InteractiveClientProtocol;
using protocol::tmux::StockClientDescriptor;
using protocol::tmux::StockClientFrame;
constexpr auto handshake_timeout = std::chrono::milliseconds(900); ///< No active-session timeout.
constexpr std::size_t output_budget = 1024 * 1024; ///< Pending pre-attachment diagnostic bytes.
constexpr std::size_t frame_budget =
    256 * 1024; ///< Identification, command, and reply queue bytes.

/** @brief Preserve borrowed terminal attributes and open-file flags across every process exit. */
class ClientTerminalRestoration {
  public:
    /** @brief Borrow standard descriptors without taking their close obligations. */
    explicit ClientTerminalRestoration(const ClientProcessOptions &options)
        : descriptors_{options.input_descriptor, options.output_descriptor,
                       options.error_descriptor} {}
    /** @brief Restore captured state even when protocol or allocation failures unwind execution. */
    ~ClientTerminalRestoration() {
        if (captured_) {
            restore_state(false);
        }
    }
    /** @brief Prevent duplicating terminal restoration ownership. */
    ClientTerminalRestoration(const ClientTerminalRestoration &) = delete;
    /** @brief Prevent replacing a live terminal restoration obligation. */
    ClientTerminalRestoration &operator=(const ClientTerminalRestoration &) = delete;
    /** @brief Validate one terminal device and save state before any descriptor transfer. */
    Result<void> capture() {
        struct stat input_status{}, output_status{};
        if (::fstat(descriptors_[0], &input_status) < 0 ||
            ::fstat(descriptors_[1], &output_status) < 0 ||
            ::tcgetattr(descriptors_[0], &attributes_) < 0 || ::isatty(descriptors_[1]) == 0 ||
            input_status.st_rdev != output_status.st_rdev) {
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument,
                          "attachment requires input and output on one terminal"});
        }
        for (std::size_t index = 0; index < descriptors_.size(); ++index) {
            flags_[index] = ::fcntl(descriptors_[index], F_GETFL);
            if (flags_[index] < 0) {
                return std::unexpected(posix::errno_error("read client descriptor flags"));
            }
        }
        captured_ = true;
        return {};
    }
    /** @brief Bound process-side writes without changing server-owned input processing. */
    Result<void> prepare_output(std::string restoration) {
        restoration_ = std::move(restoration);
        for (std::size_t index = 1; index < descriptors_.size(); ++index) {
            if (::fcntl(descriptors_[index], F_SETFL, flags_[index] | O_NONBLOCK) < 0) {
                return std::unexpected(posix::errno_error("prepare client output"));
            }
        }
        return {};
    }
    /** @brief Remember that the server entered terminal presentation before a possible abrupt loss.
     */
    void attached() noexcept { attached_ = true; }
    /** @brief Restore attributes and flags; emergency display cleanup is best effort and
     * nonblocking. */
    Result<void> restore(bool server_restored) {
        const auto failure = restore_state(server_restored);
        if (failure != 0) {
            return std::unexpected(
                TmuxError{TmuxErrorCode::io,
                          std::string("restore client terminal state: ") + std::strerror(failure)});
        }
        return {};
    }

  private:
    /** @brief Attempt every restoration step without allocation during exception unwinding. */
    int restore_state(bool server_restored) noexcept {
        if (!captured_) {
            return 0;
        }
        termios current{};
        const bool terminal_changed =
            ::tcgetattr(descriptors_[0], &current) == 0 &&
            (current.c_lflag != attributes_.c_lflag || current.c_iflag != attributes_.c_iflag ||
             current.c_oflag != attributes_.c_oflag || current.c_cflag != attributes_.c_cflag);
        if (!server_restored && (attached_ || terminal_changed) && !restoration_.empty()) {
            // Emergency display cleanup never waits for a full terminal output queue.
            const auto current_flags = ::fcntl(descriptors_[1], F_GETFL);
            if (current_flags >= 0 &&
                ::fcntl(descriptors_[1], F_SETFL, current_flags | O_NONBLOCK) == 0) {
                const auto ignored =
                    ::write(descriptors_[1], restoration_.data(), restoration_.size());
                static_cast<void>(ignored);
            }
        }
        int failure = 0;
        if (::tcsetattr(descriptors_[0], TCSANOW, &attributes_) < 0) {
            failure = errno;
        }
        for (std::size_t index = 0; index < descriptors_.size(); ++index) {
            if (::fcntl(descriptors_[index], F_SETFL, flags_[index]) < 0 && failure == 0) {
                failure = errno;
            }
        }
        captured_ = false;
        return failure;
    }

    std::array<int, 3> descriptors_; ///< Borrowed input, output, and diagnostics descriptors.
    std::array<int, 3>
        flags_{};          ///< Original open-file status flags, including shared descriptions.
    termios attributes_{}; ///< Terminal attributes captured before the server receives descriptors.
    std::string restoration_; ///< Copied terminfo exit sequences independent of ncurses lifetime.
    bool captured_ = false;   ///< A live restoration obligation exists.
    bool attached_ = false;   ///< Server presentation began and may need emergency display cleanup.
};

/** @brief Route process signals through descriptor readiness while preserving the caller's mask. */
class ClientSignals {
  public:
    /** @brief Start without changing process signal delivery. */
    ClientSignals() = default;
    /** @brief Close the signal descriptor before restoring the original process signal mask. */
    ~ClientSignals() {
        descriptor_.reset();
        if (active_) {
            if (!pipe_was_pending_) {
                sigset_t pipe_signal;
                ::sigemptyset(&pipe_signal);
                ::sigaddset(&pipe_signal, SIGPIPE);
                const timespec no_wait{};
                // Consume only a SIGPIPE produced while this standalone role owned the mask.
                ::sigtimedwait(&pipe_signal, nullptr, &no_wait);
            }
            ::sigprocmask(SIG_SETMASK, &previous_, nullptr);
        }
    }
    /** @brief Prevent duplicating signal-mask restoration. */
    ClientSignals(const ClientSignals &) = delete;
    /** @brief Prevent replacing an active process signal mask. */
    ClientSignals &operator=(const ClientSignals &) = delete;
    /** @brief Block attachment signals and create their nonblocking close-on-exec descriptor. */
    Result<void> prepare() {
        sigset_t pending;
        if (::sigpending(&pending) < 0) {
            return std::unexpected(posix::errno_error("read pending client signals"));
        }
        pipe_was_pending_ = ::sigismember(&pending, SIGPIPE) == 1;
        sigset_t selected;
        ::sigemptyset(&selected);
        for (const auto number : {SIGWINCH, SIGHUP, SIGTERM, SIGINT, SIGQUIT, SIGCONT, SIGPIPE}) {
            ::sigaddset(&selected, number);
        }
        if (::sigprocmask(SIG_BLOCK, &selected, &previous_) < 0) {
            return std::unexpected(posix::errno_error("block client signals"));
        }
        active_ = true;
        descriptor_.reset(::signalfd(-1, &selected, SFD_CLOEXEC | SFD_NONBLOCK));
        if (descriptor_.get() < 0) {
            return std::unexpected(posix::errno_error("create client signal descriptor"));
        }
        return {};
    }
    /** @brief Borrow the signal descriptor until this process role finishes. */
    int descriptor() const noexcept { return descriptor_.get(); }

  private:
    posix::OwnedFd descriptor_; ///< Owned signalfd, independent of borrowed terminal descriptors.
    sigset_t previous_{};       ///< Signal mask restored after all terminal cleanup finishes.
    bool pipe_was_pending_ = false; ///< Preserve a SIGPIPE already pending before this role.
    bool active_ = false;           ///< Original mask has been saved and must be restored.
};

/** @brief Determine UTF-8 locale support without changing process-global locale state. */
bool uses_utf8() {
    locale_t locale = ::newlocale(LC_CTYPE_MASK, "", nullptr);
    if (locale == nullptr) {
        return false;
    }
    const std::string_view codeset(::nl_langinfo_l(CODESET, locale));
    const bool result = codeset == "UTF-8" || codeset == "utf8" || codeset == "UTF8";
    ::freelocale(locale);
    return result;
}

/** @brief Copy bounded identity values before any protocol bytes leave this process. */
Result<protocol::tmux::StockClientIdentification>
client_identification(const ClientProcessOptions &options, ClientTerminfo &terminfo,
                      std::string terminal_type) {
    protocol::tmux::StockClientIdentification result;
    result.client_flags = uses_utf8() ? 0x10000 : 0; // CLIENT_UTF8 in both declared releases.
    result.terminal_type = std::move(terminal_type);
    std::array<char, 4096> tty_name{};
    if (::ttyname_r(options.input_descriptor, tty_name.data(), tty_name.size()) != 0) {
        return std::unexpected(TmuxError{TmuxErrorCode::io, "cannot identify client terminal"});
    }
    result.tty_name = tty_name.data();
    std::error_code directory_error;
    result.working_directory = std::filesystem::current_path(directory_error).string();
    if (directory_error) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::io, "cannot read client working directory"});
    }
    result.terminal_capabilities = std::move(terminfo.capabilities);
    result.process_id = static_cast<std::uint32_t>(::getpid());
    std::size_t environment_size = 0;
    for (char **entry = environ; *entry != nullptr; ++entry) {
        const auto size = ::strnlen(*entry, 64 * 1024 + 1);
        if (size > 64 * 1024 || size + 1 > 64 * 1024 - environment_size) {
            return std::unexpected(
                TmuxError{TmuxErrorCode::backpressure, "client environment exceeds 64 KiB"});
        }
        environment_size += size + 1;
        result.environment.emplace_back(*entry, size);
    }
    return result;
}

/** @brief Retain one partially transmitted protocol frame across socket readiness turns. */
struct PendingClientFrame {
    StockClientFrame frame; ///< Owned complete bytes and borrowed descriptor source identity.
    connection::StockClientWriteProgress progress; ///< Descriptor and byte delivery progress.
};
/** @brief Retain one partially delivered diagnostic chunk without merging stream ordering. */
struct PendingClientOutput {
    InteractiveClientProtocol::OutputChunk chunk; ///< Owned bytes and selected standard stream.
    std::size_t written = 0; ///< Successfully delivered prefix within the owned chunk.
};

/** @brief Coordinate socket, signal, and output readiness without reading terminal input. */
class ClientProcess {
  public:
    /** @brief Adopt prepared protocol state while borrowing the connected process resources. */
    ClientProcess(const ClientProcessOptions &options, int socket,
                  ClientTerminalRestoration &terminal, const ClientSignals &signals,
                  InteractiveClientProtocol protocol)
        : options_(options), socket_(socket), terminal_(terminal), signals_(signals),
          protocol_(std::move(protocol)) {}
    /** @brief Send validated identification and run until completion or transport failure. */
    Result<int> run(std::vector<StockClientFrame> initial) {
        if (auto queued = enqueue(std::move(initial)); !queued) {
            return std::unexpected(queued.error());
        }
        deadline_ = Clock::now() + handshake_timeout;
        for (;;) {
            if (completed_ && output_.empty() && frames_.empty()) {
                if (auto restored = terminal_.restore(true); !restored) {
                    return std::unexpected(restored.error());
                }
                return completed_->status;
            }
            const auto now = Clock::now();
            if (deadline_ && now >= *deadline_) {
                return std::unexpected(TmuxError{TmuxErrorCode::timeout,
                                                 "client attachment or exit handshake timed out"});
            }
            if (!output_.empty() && now >= output_deadline_) {
                return std::unexpected(
                    TmuxError{TmuxErrorCode::backpressure, "client diagnostic output stalled"});
            }
            auto effective_deadline = deadline_;
            if (!output_.empty() &&
                (!effective_deadline || output_deadline_ < *effective_deadline)) {
                effective_deadline = output_deadline_;
            }
            const int timeout = effective_deadline
                                    ? static_cast<int>(std::chrono::ceil<std::chrono::milliseconds>(
                                                           *effective_deadline - now)
                                                           .count())
                                    : -1;
            std::array<pollfd, 3> interests{
                {{completed_ && frames_.empty() ? -1 : socket_,
                  static_cast<short>((completed_ ? 0 : POLLIN) | (frames_.empty() ? 0 : POLLOUT)),
                  0},
                 {signals_.descriptor(), POLLIN, 0},
                 {output_.empty() ? -1 : output_descriptor(output_.front().chunk.destination),
                  POLLOUT, 0}}};
            if (::poll(interests.data(), interests.size(), timeout) < 0) {
                if (errno == EINTR) {
                    continue;
                }
                return std::unexpected(posix::errno_error("poll client descriptors"));
            }
            if ((interests[0].revents & POLLNVAL) != 0) {
                return std::unexpected(
                    TmuxError{TmuxErrorCode::closed, "client socket descriptor is invalid"});
            }
            if (interests[1].revents != 0) {
                if (auto signalled = receive_signals(); !signalled) {
                    return std::unexpected(signalled.error());
                }
            }
            if ((interests[0].revents & POLLOUT) != 0) {
                if (auto sent = send_frame(); !sent) {
                    return std::unexpected(sent.error());
                }
            }
            if (!completed_ && (interests[0].revents & (POLLIN | POLLHUP | POLLERR)) != 0) {
                if (auto received = receive_server(); !received) {
                    return std::unexpected(received.error());
                }
            }
            if (!output_.empty() && interests[2].revents != 0) {
                if (auto delivered = deliver_output(); !delivered) {
                    return std::unexpected(delivered.error());
                }
            }
        }
    }

  private:
    /** @brief Resolve only a validated output destination into its borrowed process descriptor. */
    int output_descriptor(InteractiveClientProtocol::OutputDestination destination) const noexcept {
        return destination == InteractiveClientProtocol::OutputDestination::standard_output
                   ? options_.output_descriptor
                   : options_.error_descriptor;
    }
    /** @brief Bound pending wire bytes before admitting a complete group of protocol replies. */
    Result<void> enqueue(std::vector<StockClientFrame> frames) {
        std::size_t added = 0;
        for (const auto &frame : frames) {
            if (frame.bytes.size() > frame_budget - added) {
                return std::unexpected(
                    TmuxError{TmuxErrorCode::backpressure, "client frame queue full"});
            }
            added += frame.bytes.size();
        }
        if (added > frame_budget - pending_frame_bytes_) {
            return std::unexpected(
                TmuxError{TmuxErrorCode::backpressure, "client frame queue full"});
        }
        pending_frame_bytes_ += added;
        for (auto &frame : frames) {
            frames_.push_back({std::move(frame), {}});
        }
        return {};
    }
    /** @brief Advance one queued frame, preserving the one-time descriptor transfer after short
     * writes. */
    Result<void> send_frame() {
        auto &pending = frames_.front();
        int descriptor = -1;
        if (pending.frame.descriptor == StockClientDescriptor::standard_input) {
            descriptor = options_.input_descriptor;
        } else if (pending.frame.descriptor == StockClientDescriptor::standard_output) {
            descriptor = options_.output_descriptor;
        }
        auto complete = connection::advance_stock_client_frame(socket_, pending.frame, descriptor,
                                                               pending.progress);
        if (!complete) {
            return std::unexpected(complete.error());
        }
        if (*complete) {
            pending_frame_bytes_ -= pending.frame.bytes.size();
            frames_.pop_front();
        }
        return {};
    }
    /** @brief Read one bounded traffic chunk and reject unexpected descriptor transfers without
     * leaks. */
    Result<void> receive_server() {
        std::array<std::uint8_t, 8192> bytes{};
        alignas(cmsghdr) std::array<unsigned char, CMSG_SPACE(16 * sizeof(int))> control{};
        iovec vector{bytes.data(), bytes.size()};
        msghdr message{};
        message.msg_iov = &vector;
        message.msg_iovlen = 1;
        message.msg_control = control.data();
        message.msg_controllen = control.size();
        const auto count = ::recvmsg(socket_, &message, MSG_CMSG_CLOEXEC);
        if (count < 0 && (errno == EAGAIN || errno == EINTR)) {
            return {};
        }
        if (count < 0) {
            return std::unexpected(posix::errno_error("read client server traffic"));
        }
        bool unexpected_descriptors = (message.msg_flags & MSG_CTRUNC) != 0;
        for (auto *header = CMSG_FIRSTHDR(&message); header != nullptr;
             header = CMSG_NXTHDR(&message, header)) {
            if (header->cmsg_level == SOL_SOCKET && header->cmsg_type == SCM_RIGHTS) {
                unexpected_descriptors = true;
                const auto descriptor_count = (header->cmsg_len - CMSG_LEN(0)) / sizeof(int);
                for (std::size_t index = 0; index < descriptor_count; ++index) {
                    int descriptor;
                    std::memcpy(&descriptor, CMSG_DATA(header) + index * sizeof(int), sizeof(int));
                    ::close(descriptor);
                }
            }
        }
        if (unexpected_descriptors) {
            return std::unexpected(
                TmuxError{TmuxErrorCode::protocol, "server sent unexpected client descriptors"});
        }
        if (count == 0) {
            return std::unexpected(TmuxError{TmuxErrorCode::closed,
                                             "server connection closed before acknowledged exit"});
        }
        auto outcome = protocol_.receive_server_traffic(
            std::span(bytes).first(static_cast<std::size_t>(count)));
        if (!outcome) {
            return std::unexpected(outcome.error());
        }
        if (auto queued = enqueue(std::move(outcome->client_replies)); !queued) {
            return queued;
        }
        for (auto &chunk : outcome->output) {
            if (auto queued = enqueue_output(std::move(chunk)); !queued) {
                return queued;
            }
        }
        if (outcome->attachment_started) {
            was_attached_ = true;
            terminal_.attached();
        }
        if (protocol_.phase() == InteractiveClientProtocol::Phase::attached ||
            protocol_.phase() == InteractiveClientProtocol::Phase::suspended) {
            terminal_.attached();
            deadline_.reset();
        } else if (protocol_.phase() == InteractiveClientProtocol::Phase::exiting && !deadline_) {
            deadline_ = Clock::now() + handshake_timeout;
        }
        if (outcome->suspension_requested) {
            // The server restored its terminal before requesting process suspension.
            ::kill(::getpid(), SIGSTOP);
        }
        if (outcome->completed_exit) {
            completed_ = std::move(outcome->completed_exit);
            if (!completed_->reason.empty()) {
                const auto message =
                    was_attached_ ? "[" + completed_->reason + "]\n" : completed_->reason + "\n";
                const auto destination =
                    was_attached_ ? InteractiveClientProtocol::OutputDestination::standard_output
                                  : InteractiveClientProtocol::OutputDestination::standard_error;
                return enqueue_output({destination, {message.begin(), message.end()}});
            }
        }
        return {};
    }
    /** @brief Bound ordered output from command streams and final server exit diagnostics. */
    Result<void> enqueue_output(InteractiveClientProtocol::OutputChunk chunk) {
        if (chunk.bytes.empty()) {
            return {};
        }
        if (chunk.bytes.size() > output_budget - pending_output_bytes_) {
            return std::unexpected(
                TmuxError{TmuxErrorCode::backpressure, "client diagnostic output queue full"});
        }
        if (output_.empty()) {
            output_deadline_ = Clock::now() + handshake_timeout;
        }
        pending_output_bytes_ += chunk.bytes.size();
        output_.push_back({std::move(chunk), 0});
        return {};
    }
    /** @brief Deliver one nonblocking output suffix while retaining interleaved stream order. */
    Result<void> deliver_output() {
        auto &pending = output_.front();
        const auto descriptor = output_descriptor(pending.chunk.destination);
        const auto current_flags = ::fcntl(descriptor, F_GETFL);
        if (current_flags < 0 || ::fcntl(descriptor, F_SETFL, current_flags | O_NONBLOCK) < 0) {
            return std::unexpected(posix::errno_error("prepare client command output"));
        }
        const auto count = ::write(descriptor, pending.chunk.bytes.data() + pending.written,
                                   pending.chunk.bytes.size() - pending.written);
        if (count < 0 && (errno == EINTR || errno == EAGAIN)) {
            return {};
        }
        if (count <= 0) {
            return std::unexpected(posix::errno_error("write client command output"));
        }
        pending.written += static_cast<std::size_t>(count);
        pending_output_bytes_ -= static_cast<std::size_t>(count);
        output_deadline_ = Clock::now() + handshake_timeout;
        if (pending.written == pending.chunk.bytes.size()) {
            output_.pop_front();
        }
        return {};
    }
    /** @brief Translate one pending process signal into a protocol action or explicit cancellation.
     */
    Result<void> receive_signals() {
        signalfd_siginfo information{};
        const auto count = ::read(signals_.descriptor(), &information, sizeof(information));
        if (count < 0 && (errno == EAGAIN || errno == EINTR)) {
            return {};
        }
        if (count != sizeof(information)) {
            return std::unexpected(posix::errno_error("read client signal"));
        }
        Result<std::vector<StockClientFrame>> replies = std::vector<StockClientFrame>{};
        if (information.ssi_signo == SIGWINCH) {
            if (protocol_.phase() == InteractiveClientProtocol::Phase::attached) {
                replies = protocol_.resize();
            }
        } else if (information.ssi_signo == SIGCONT) {
            if (protocol_.phase() == InteractiveClientProtocol::Phase::attached ||
                protocol_.phase() == InteractiveClientProtocol::Phase::suspended) {
                replies = protocol_.resume();
            }
        } else {
            if (protocol_.phase() == InteractiveClientProtocol::Phase::awaiting) {
                return std::unexpected(
                    TmuxError{TmuxErrorCode::cancelled, "client cancelled before attachment"});
            }
            replies = protocol_.request_exit();
            if (!deadline_) {
                deadline_ = Clock::now() + handshake_timeout;
            }
        }
        if (!replies) {
            return std::unexpected(replies.error());
        }
        return enqueue(std::move(*replies));
    }

    const ClientProcessOptions &options_; ///< Borrowed values live through run_client_process.
    int socket_; ///< Borrowed nonblocking socket owned by the outer process scope.
    ClientTerminalRestoration
        &terminal_;                ///< Fallback restoration independent of protocol completion.
    const ClientSignals &signals_; ///< Process-owned readiness source for lifecycle signals.
    InteractiveClientProtocol protocol_;     ///< Pure selected-profile attachment state.
    std::deque<PendingClientFrame> frames_;  ///< Bounded ordered outbound frames.
    std::deque<PendingClientOutput> output_; ///< Bounded ordered command-output chunks.
    std::size_t pending_frame_bytes_ =
        0; ///< Unsent frame bytes, including partly delivered frames.
    std::size_t pending_output_bytes_ = 0; ///< Undelivered diagnostic bytes.
    std::optional<Clock::time_point>
        deadline_;                        ///< Present only during bounded lifecycle handshakes.
    Clock::time_point output_deadline_{}; ///< Refreshes only after diagnostic delivery advances.
    bool was_attached_ = false; ///< Select attached feedback when READY and EXIT share a read.
    std::optional<InteractiveClientProtocol::Exit> completed_; ///< Final remote process result.
};
} // namespace

Result<int> run_client_process(const ClientProcessOptions &options,
                               std::span<const std::string> command) {
    // Destroy the terminal guard before restoring the signal mask, including exceptional exits.
    ClientSignals signals;
    ClientTerminalRestoration terminal(options);
    if (auto captured = terminal.capture(); !captured) {
        return std::unexpected(captured.error());
    }
    const auto *terminal_environment = std::getenv("TERM");
    const std::string terminal_type = terminal_environment == nullptr ? "" : terminal_environment;
    auto terminfo = read_client_terminfo(terminal_type, options.output_descriptor);
    if (!terminfo) {
        return std::unexpected(terminfo.error());
    }
    auto identification = client_identification(options, *terminfo, terminal_type);
    if (!identification) {
        return std::unexpected(identification.error());
    }
    InteractiveClientProtocol protocol(options.profile);
    auto initial = protocol.begin(*identification, command);
    if (!initial)
        return std::unexpected(initial.error());
    auto socket = connect_or_start_server(options.endpoint, options.start_policy,
                                          Clock::now() + handshake_timeout);
    if (!socket) {
        return std::unexpected(socket.error());
    }
    if (auto prepared = signals.prepare(); !prepared)
        return std::unexpected(prepared.error());
    if (auto prepared = terminal.prepare_output(std::move(terminfo->restoration)); !prepared)
        return std::unexpected(prepared.error());
    ClientProcess process(options, socket->get(), terminal, signals, std::move(protocol));
    return process.run(std::move(*initial));
}
} // namespace tmux_cxx
