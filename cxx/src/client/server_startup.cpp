#include "client/server_startup.hpp"

#include "connection/server_socket_lock.hpp"
#include "connection/stock_client_transport.hpp"
#include "platform/posix/errno_error.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <climits>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <linux/close_range.h>
#include <optional>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/file.h>
#include <sys/inotify.h>
#include <sys/prctl.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utility>
#include <variant>
#include <vector>

namespace tmux_cxx {
namespace {
using Clock = std::chrono::steady_clock; ///< Shared absolute startup and retirement clock.
using connection::StockServerConnectAttempt;
using posix::OwnedFd;

/** @brief Name readiness without treating daemon exit as a successful startup. */
enum class StartupWake { descriptor, child_exit };

/** @brief Reject expired or cancelled startup before creating another resource. */
Result<void> check_startup(std::stop_token cancellation, Clock::time_point deadline) {
    if (cancellation.stop_requested())
        return std::unexpected(TmuxError{TmuxErrorCode::cancelled, "server startup cancelled"});
    if (Clock::now() >= deadline)
        return std::unexpected(TmuxError{TmuxErrorCode::timeout, "server startup timed out"});
    return {};
}

/** @brief Wait for descriptor, cancellation, or owned-child exit under one absolute deadline. */
Result<StartupWake> await_startup(int descriptor, int cancellation_descriptor,
                                  std::stop_token cancellation, Clock::time_point deadline,
                                  int child_descriptor = -1) {
    for (;;) {
        const auto remaining =
            std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count();
        if (remaining <= 0)
            return std::unexpected(TmuxError{TmuxErrorCode::timeout, "server startup timed out"});
        std::array<pollfd, 3> descriptors{{{descriptor, POLLIN, 0},
                                           {cancellation_descriptor, POLLIN, 0},
                                           {child_descriptor, POLLIN, 0}}};
        const auto ready = ::poll(descriptors.data(), descriptors.size(),
                                  static_cast<int>(std::min<std::int64_t>(remaining, INT_MAX)));
        if (ready < 0) {
            if (errno == EINTR)
                continue;
            return std::unexpected(posix::errno_error("server startup poll"));
        }
        if (ready == 0)
            return std::unexpected(TmuxError{TmuxErrorCode::timeout, "server startup timed out"});
        if (descriptors[0].revents != 0)
            return StartupWake::descriptor;
        if (cancellation.stop_requested() || descriptors[1].revents != 0)
            return std::unexpected(TmuxError{TmuxErrorCode::cancelled, "server startup cancelled"});
        if (descriptors[2].revents != 0)
            return StartupWake::child_exit;
    }
}

/** @brief Validate or create only the private default namespace, leaving explicit parents
 * untouched. */
Result<void> check_default_directory(const ServerEndpoint &endpoint, bool create) {
    if (endpoint.origin != ServerEndpointOrigin::default_path)
        return {};
    const auto directory = std::filesystem::path(endpoint.socket_path).parent_path().string();
    if (create && ::mkdir(directory.c_str(), 0700) < 0 && errno != EEXIST)
        return std::unexpected(posix::errno_error("create default server directory"));
    struct stat identity{};
    if (::lstat(directory.c_str(), &identity) < 0) {
        if (!create && errno == ENOENT)
            return {};
        return std::unexpected(posix::errno_error("inspect default server directory"));
    }
    if (!S_ISDIR(identity.st_mode) || identity.st_uid != ::getuid() ||
        (identity.st_mode & 0777) != 0700)
        return std::unexpected(
            TmuxError{TmuxErrorCode::io, "default server directory must be owned and mode 0700"});
    return {};
}

/** @brief Accept absent paths or owned socket nodes while rejecting links and unrelated files. */
Result<std::optional<struct stat>> inspect_socket(const std::string &path) {
    struct stat identity{};
    if (::lstat(path.c_str(), &identity) < 0) {
        if (errno == ENOENT)
            return std::optional<struct stat>{};
        return std::unexpected(posix::errno_error("inspect server socket"));
    }
    if (!S_ISSOCK(identity.st_mode) || identity.st_uid != ::getuid())
        return std::unexpected(
            TmuxError{TmuxErrorCode::io, "server endpoint must be an owned socket node"});
    return std::optional<struct stat>{identity};
}

/** @brief Connect only after validating the selected socket's filesystem identity and ownership. */
Result<StockServerConnectAttempt> connect_existing(const std::string &path,
                                                   Clock::time_point deadline) {
    if (auto safe = inspect_socket(path); !safe)
        return std::unexpected(safe.error());
    return connection::try_connect_stock_server(path, deadline);
}

/** @brief Verify a single-link owner-only lock still occupies the path opened for startup. */
Result<void> check_lock_identity(int descriptor, const std::string &path) {
    if (!connection::server_socket_lock_matches(descriptor, path))
        return std::unexpected(TmuxError{
            TmuxErrorCode::io, "server startup lock must retain one owned mode-0600 file"});
    return {};
}

/** @brief Acquire the startup lock using owner-close readiness instead of retry sleeps. */
Result<connection::ServerSocketLock> acquire_startup_lock(const std::string &path,
                                                          int cancellation_descriptor,
                                                          std::stop_token cancellation,
                                                          Clock::time_point deadline) {
    auto opened = connection::open_server_socket_lock(path);
    if (!opened)
        return std::unexpected(opened.error());
    auto lock = std::move(*opened);
    OwnedFd watcher(::inotify_init1(IN_CLOEXEC | IN_NONBLOCK));
    if (watcher.get() < 0)
        return std::unexpected(posix::errno_error("watch server startup lock"));
    const auto watch_path = "/proc/self/fd/" + std::to_string(lock.get());
    if (::inotify_add_watch(watcher.get(), watch_path.c_str(),
                            IN_CLOSE_WRITE | IN_CLOSE_NOWRITE | IN_MOVE_SELF | IN_DELETE_SELF) < 0)
        return std::unexpected(posix::errno_error("watch server startup lock"));
    for (;;) {
        if (auto active = check_startup(cancellation, deadline); !active)
            return std::unexpected(active.error());
        if (auto safe = check_lock_identity(lock.get(), path); !safe)
            return std::unexpected(safe.error());
        if (::flock(lock.get(), LOCK_EX | LOCK_NB) == 0)
            return lock;
        if (errno == EINTR)
            continue;
        if (errno != EAGAIN && errno != EWOULDBLOCK)
            return std::unexpected(posix::errno_error("acquire server startup lock"));
        if (auto ready =
                await_startup(watcher.get(), cancellation_descriptor, cancellation, deadline);
            !ready)
            return std::unexpected(ready.error());
        alignas(inotify_event) std::array<unsigned char, 4096> events{};
        const auto received = ::read(watcher.get(), events.data(), events.size());
        if (received < 0 && (errno == EINTR || errno == EAGAIN))
            continue;
        if (received <= 0)
            return std::unexpected(posix::errno_error("read server startup lock events"));
        for (std::size_t offset = 0;
             offset + sizeof(inotify_event) <= static_cast<std::size_t>(received);) {
            const auto *event = reinterpret_cast<const inotify_event *>(events.data() + offset);
            if ((event->mask & (IN_MOVE_SELF | IN_DELETE_SELF | IN_IGNORED | IN_Q_OVERFLOW)) != 0)
                return std::unexpected(
                    TmuxError{TmuxErrorCode::io, "server startup lock identity changed"});
            offset += sizeof(inotify_event) + event->len;
        }
    }
}

/** @brief Remove one previously inspected stale socket only while its original identity remains. */
Result<void> remove_stale_socket(const std::string &path, const std::optional<struct stat> &stale) {
    if (!stale)
        return {};
    auto current = inspect_socket(path);
    if (!current)
        return std::unexpected(current.error());
    if (!*current || (*current)->st_dev != stale->st_dev || (*current)->st_ino != stale->st_ino)
        return std::unexpected(
            TmuxError{TmuxErrorCode::io, "server socket identity changed during startup"});
    if (::unlink(path.c_str()) < 0)
        return std::unexpected(posix::errno_error("remove stale server socket"));
    return {};
}

/** @brief Preserve both endpoint nodes if either socket is still accepting connections. */
Result<void> remove_stale_endpoints(const std::string &path, Clock::time_point deadline) {
    auto stock = inspect_socket(path);
    auto native = inspect_socket(path + ".native");
    if (!stock)
        return std::unexpected(stock.error());
    if (!native)
        return std::unexpected(native.error());
    for (const auto &candidate :
         {std::pair{path, &*stock}, std::pair{path + ".native", &*native}}) {
        if (!*candidate.second)
            continue;
        auto attempted = connection::try_connect_stock_server(candidate.first, deadline);
        if (!attempted)
            return std::unexpected(attempted.error());
        if (std::holds_alternative<OwnedFd>(*attempted))
            return std::unexpected(
                TmuxError{TmuxErrorCode::io, "server endpoint is still live during stale cleanup"});
    }
    if (auto removed = remove_stale_socket(path, *stock); !removed)
        return removed;
    return remove_stale_socket(path + ".native", *native);
}

/** @brief Keep owned startup descriptors outside vacant standard-descriptor slots. */
Result<void> normalize_startup_descriptor(OwnedFd &descriptor) {
    if (descriptor.get() >= 3)
        return {};
    const auto normalized = ::fcntl(descriptor.get(), F_DUPFD_CLOEXEC, 3);
    if (normalized < 0)
        return std::unexpected(posix::errno_error("normalize daemon descriptor"));
    descriptor.reset(normalized);
    return {};
}

/** @brief Normalize child sources above fixed inherited descriptors without closing caller
 * descriptors. */
Result<OwnedFd> duplicate_child_source(int descriptor) {
    OwnedFd copy(::fcntl(descriptor, F_DUPFD_CLOEXEC, 5));
    if (copy.get() < 0)
        return std::unexpected(posix::errno_error("prepare daemon descriptor"));
    return copy;
}

/** @brief Retain one direct intermediate child until bounded collection completes. */
class StartupIntermediate {
  public:
    /** @brief Adopt the direct child before any fallible parent-side setup. */
    explicit StartupIntermediate(pid_t child) : child_(child) {}
    /** @brief Stop any uncollected intermediate without targeting its persistent daemon. */
    ~StartupIntermediate() {
        if (child_ > 0) {
            signal_stop();
            ::waitpid(child_, nullptr, WNOHANG);
        }
    }
    /** @brief Prevent duplicating the intermediate's collection obligation. */
    StartupIntermediate(const StartupIntermediate &) = delete;
    /** @brief Prevent replacing an uncollected direct child. */
    StartupIntermediate &operator=(const StartupIntermediate &) = delete;
    /** @brief Establish PID-stable readiness after unused parent descriptors have closed. */
    Result<void> observe() {
        readiness_.reset(static_cast<int>(::syscall(SYS_pidfd_open, child_, 0)));
        if (readiness_.get() < 0)
            return std::unexpected(posix::errno_error("observe startup intermediate"));
        return normalize_startup_descriptor(readiness_);
    }
    /** @brief Borrow the direct child's exit readiness until collection. */
    int descriptor() const { return readiness_.get(); }
    /** @brief Collect the intermediate without signalling a daemon whose R already committed. */
    Result<void> collect(Clock::time_point deadline) {
        for (;;) {
            const auto waited = ::waitpid(child_, nullptr, WNOHANG);
            if (waited == child_ || (waited < 0 && errno == ECHILD)) {
                child_ = -1;
                return {};
            }
            if (waited < 0 && errno != EINTR)
                return std::unexpected(posix::errno_error("reap startup intermediate"));
            const auto remaining =
                std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count();
            if (remaining <= 0 || readiness_.get() < 0)
                return std::unexpected(TmuxError{TmuxErrorCode::timeout,
                                                 "startup intermediate collection is unproven"});
            pollfd exit{readiness_.get(), POLLIN, 0};
            if (::poll(&exit, 1, static_cast<int>(remaining)) < 0 && errno != EINTR)
                return std::unexpected(posix::errno_error("await startup intermediate exit"));
        }
    }
    /** @brief Kill only an uncollected intermediate and retain the caller's retirement bound. */
    Result<void> retire(Clock::time_point deadline) {
        signal_stop();
        return collect(deadline);
    }

  private:
    /** @brief Signal this unreaped direct child without risking PID reuse. */
    void signal_stop() const {
        if (readiness_.get() >= 0)
            ::syscall(SYS_pidfd_send_signal, readiness_.get(), SIGKILL, nullptr, 0);
        else
            ::kill(child_, SIGKILL);
    }
    pid_t child_;       ///< Positive owned child PID until bounded collection succeeds.
    OwnedFd readiness_; ///< PID-stable readiness, allocated after parent-side descriptor cleanup.
};

/** @brief Hold termination authority over the daemon only until forwarded readiness commits it. */
class UncommittedDaemon {
  public:
    /** @brief Start before the intermediate has transferred daemon ownership. */
    UncommittedDaemon() = default;
    /** @brief Request termination of an uncommitted daemon during failure unwinding. */
    ~UncommittedDaemon() { stop(); }
    /** @brief Prevent sharing the daemon's pre-readiness termination authority. */
    UncommittedDaemon(const UncommittedDaemon &) = delete;
    /** @brief Prevent replacing a live startup obligation. */
    UncommittedDaemon &operator=(const UncommittedDaemon &) = delete;
    /** @brief Adopt the PID-stable descriptor before releasing the daemon's execution gate. */
    void adopt(OwnedFd descriptor) { descriptor_ = std::move(descriptor); }
    /** @brief Stop only a daemon whose readiness has not been observed. */
    void stop() const noexcept {
        if (ownership_ == Ownership::starting && descriptor_.get() >= 0)
            ::syscall(SYS_pidfd_send_signal, descriptor_.get(), SIGKILL, nullptr, 0);
    }
    /** @brief Permanently relinquish termination authority immediately after receiving R. */
    void commit() noexcept { ownership_ = Ownership::persistent; }
    /** @brief Prove termination without attempting to reap the intermediate's direct child. */
    Result<void> await_exit(Clock::time_point deadline) const {
        if (descriptor_.get() < 0)
            return {};
        for (;;) {
            const auto remaining =
                std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count();
            pollfd exit{descriptor_.get(), POLLIN, 0};
            const auto ready =
                ::poll(&exit, 1, static_cast<int>(std::max<std::int64_t>(0, remaining)));
            if (ready > 0)
                return {};
            if (ready < 0 && errno == EINTR)
                continue;
            if (ready < 0)
                return std::unexpected(posix::errno_error("await uncommitted daemon exit"));
            return std::unexpected(
                TmuxError{TmuxErrorCode::timeout, "uncommitted daemon retirement is unproven"});
        }
    }

  private:
    /** @brief Distinguish startup termination authority from committed persistent ownership. */
    enum class Ownership { starting, persistent };
    OwnedFd descriptor_; ///< Grandchild pidfd transferred before its execution gate opens.
    Ownership ownership_ = Ownership::starting; ///< R permanently ends local termination authority.
};

/** @brief Borrow preallocated descriptors and immutable exec inputs across the two forks. */
struct DaemonLaunch {
    int control;     ///< Intermediate side of the private P(pidfd), G, R packet channel.
    int ready_read;  ///< Intermediate receives the daemon's listener-readiness byte.
    int ready_write; ///< Daemon maps this source to descriptor 3 before exec.
    int gate_read;   ///< Daemon blocks until its pidfd has reached the original client.
    int gate_write;  ///< Intermediate releases execution after receiving G.
    int server;      ///< Daemon maps the initial stock connection to descriptor 4.
    int null;        ///< Daemon redirects its standard descriptors to this null device.
    int lock;        ///< Shared startup-lock description retained until R forwarding or retirement.
    std::array<int, 5> close_before_fork; ///< Unneeded parent and unduplicated descriptor copies.
    pid_t parent; ///< Original client's identity, checked after installing parent-death delivery.
    const std::string &lock_path; ///< Borrowed path remains valid in the forked address-space copy.
    char *const *arguments;       ///< Fully prepared exec arguments, terminated by nullptr.
    char *const *environment;     ///< Fully prepared exec environment, terminated by nullptr.
    Clock::time_point deadline;   ///< Original absolute bound, including child retirement.
};

/** @brief Reset daemon-owned dispositions without changing unrelated parent process state. */
bool reset_daemon_signals() noexcept {
    struct sigaction action{};
    action.sa_handler = SIG_DFL;
    ::sigemptyset(&action.sa_mask);
    for (const int signal : {SIGCHLD, SIGTERM, SIGINT, SIGPIPE, SIGHUP, SIGQUIT}) {
        if (::sigaction(signal, &action, nullptr) < 0)
            return false;
    }
    return true;
}

/** @brief Execute only after the original client owns this daemon's pidfd. */
[[noreturn]] void exec_gated_daemon(const DaemonLaunch &launch, pid_t intermediate) noexcept {
    ::close(launch.control);
    ::close(launch.ready_read);
    ::close(launch.gate_write);
    if (::prctl(PR_SET_PDEATHSIG, SIGKILL) < 0 || ::getppid() != intermediate)
        ::_exit(127);
    char gate = 0;
    ssize_t received;
    do {
        received = ::read(launch.gate_read, &gate, 1);
    } while (received < 0 && errno == EINTR);
    sigset_t empty;
    ::sigemptyset(&empty);
    if (received != 1 || gate != 'G' || !reset_daemon_signals() ||
        ::syscall(SYS_close_range, 3U, UINT_MAX, CLOSE_RANGE_CLOEXEC) < 0 ||
        ::dup2(launch.ready_write, 3) < 0 || ::dup2(launch.server, 4) < 0 ||
        ::dup2(launch.null, STDIN_FILENO) < 0 || ::dup2(launch.null, STDOUT_FILENO) < 0 ||
        ::dup2(launch.null, STDERR_FILENO) < 0 || ::sigprocmask(SIG_SETMASK, &empty, nullptr) < 0)
        ::_exit(127);
    ::execve("/proc/self/exe", launch.arguments, launch.environment);
    ::_exit(127);
}

/** @brief Transfer exactly one PID-stable descriptor over the private startup channel. */
bool send_daemon_pidfd(int control, int descriptor) noexcept {
    char tag = 'P';
    iovec payload{&tag, 1};
    alignas(cmsghdr) std::array<unsigned char, CMSG_SPACE(sizeof(int))> ancillary{};
    msghdr message{};
    message.msg_iov = &payload;
    message.msg_iovlen = 1;
    message.msg_control = ancillary.data();
    message.msg_controllen = ancillary.size();
    auto *header = CMSG_FIRSTHDR(&message);
    header->cmsg_level = SOL_SOCKET;
    header->cmsg_type = SCM_RIGHTS;
    header->cmsg_len = CMSG_LEN(sizeof(int));
    std::memcpy(CMSG_DATA(header), &descriptor, sizeof(descriptor));
    ssize_t sent;
    do {
        sent = ::sendmsg(control, &message, MSG_NOSIGNAL);
    } while (sent < 0 && errno == EINTR);
    return sent == 1;
}

/** @brief Kill and collect only the intermediate's own uncommitted daemon within its inherited
 * bound. */
[[noreturn]] void abort_daemon_child(pid_t child, int descriptor,
                                     Clock::time_point deadline) noexcept {
    if (descriptor >= 0)
        ::syscall(SYS_pidfd_send_signal, descriptor, SIGKILL, nullptr, 0);
    else
        ::kill(child, SIGKILL);
    for (;;) {
        const auto waited = ::waitpid(child, nullptr, WNOHANG);
        if (waited == child || (waited < 0 && errno == ECHILD))
            ::_exit(1);
        const auto remaining =
            std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count();
        if (descriptor < 0 || remaining <= 0 || (waited < 0 && errno != EINTR))
            ::_exit(127);
        pollfd exited{descriptor, POLLIN, 0};
        if (::poll(&exited, 1, static_cast<int>(remaining)) < 0 && errno != EINTR)
            ::_exit(127);
    }
}

/** @brief Own the gated daemon until readiness forwarding commits it, then exit for parent
 * collection. */
[[noreturn]] void run_startup_intermediate(const DaemonLaunch &launch) noexcept {
    for (const auto descriptor : launch.close_before_fork)
        ::close(descriptor);
    sigset_t selected;
    ::sigemptyset(&selected);
    ::sigaddset(&selected, SIGTERM);
    ::sigaddset(&selected, SIGPIPE);
    if (!reset_daemon_signals() || ::sigprocmask(SIG_BLOCK, &selected, nullptr) < 0 ||
        ::prctl(PR_SET_PDEATHSIG, SIGTERM) < 0 || ::getppid() != launch.parent || ::setsid() < 0)
        ::_exit(127);
    const auto parent_signal = ::signalfd(-1, &selected, SFD_CLOEXEC | SFD_NONBLOCK);
    if (parent_signal < 0)
        ::_exit(127);
    const auto intermediate = ::getpid();
    const auto child = ::fork();
    if (child < 0)
        ::_exit(127);
    if (child == 0)
        exec_gated_daemon(launch, intermediate);
    ::close(launch.gate_read);
    ::close(launch.ready_write);
    ::close(launch.server);
    ::close(launch.null);
    const auto daemon = static_cast<int>(::syscall(SYS_pidfd_open, child, 0));
    if (daemon < 0 || !send_daemon_pidfd(launch.control, daemon))
        abort_daemon_child(child, daemon, launch.deadline);
    bool released = false;
    for (;;) {
        const auto remaining =
            std::chrono::ceil<std::chrono::milliseconds>(launch.deadline - Clock::now()).count();
        if (remaining <= 0)
            abort_daemon_child(child, daemon, launch.deadline);
        std::array<pollfd, 4> descriptors{{{launch.control, POLLIN, 0},
                                           {released ? launch.ready_read : -1, POLLIN, 0},
                                           {daemon, POLLIN, 0},
                                           {parent_signal, POLLIN, 0}}};
        const auto ready =
            ::poll(descriptors.data(), descriptors.size(), static_cast<int>(remaining));
        if (ready < 0 && errno == EINTR)
            continue;
        if (ready <= 0 || descriptors[3].revents != 0 ||
            (descriptors[0].revents & (POLLHUP | POLLERR | POLLNVAL)) != 0)
            abort_daemon_child(child, daemon, launch.deadline);
        if ((descriptors[0].revents & POLLIN) != 0) {
            char gate = 0;
            const auto received = ::recv(launch.control, &gate, 1, 0);
            if (released || received != 1 || gate != 'G' || ::write(launch.gate_write, "G", 1) != 1)
                abort_daemon_child(child, daemon, launch.deadline);
            ::close(launch.gate_write);
            released = true;
        }
        if (descriptors[1].revents != 0) {
            char ready_byte = 0;
            if (::read(launch.ready_read, &ready_byte, 1) != 1 || ready_byte != 'R' ||
                !connection::server_socket_lock_matches(launch.lock, launch.lock_path) ||
                ::send(launch.control, "R", 1, MSG_NOSIGNAL) != 1)
                abort_daemon_child(child, daemon, launch.deadline);
            ::_exit(0);
        }
        if (descriptors[2].revents != 0)
            abort_daemon_child(child, daemon, launch.deadline);
    }
}

/** @brief Mark readiness packets without admitting an impossible descriptor-bearing commitment. */
struct DaemonReady {};
/** @brief Preserve the two closed alternatives in the private startup handoff. */
using StartupPacket = std::variant<OwnedFd, DaemonReady>;

/** @brief Receive one startup packet while closing every unexpected transferred descriptor. */
Result<StartupPacket> receive_startup_packet(int control) {
    char tag = 0;
    iovec payload{&tag, 1};
    alignas(cmsghdr) std::array<unsigned char, CMSG_SPACE(2 * sizeof(int))> ancillary{};
    msghdr message{};
    message.msg_iov = &payload;
    message.msg_iovlen = 1;
    message.msg_control = ancillary.data();
    message.msg_controllen = ancillary.size();
    ssize_t received;
    do {
        received = ::recvmsg(control, &message, MSG_CMSG_CLOEXEC);
    } while (received < 0 && errno == EINTR);
    OwnedFd descriptor;
    std::size_t descriptor_count = 0;
    bool unexpected = false;
    for (auto *header = CMSG_FIRSTHDR(&message); received > 0 && header;
         header = CMSG_NXTHDR(&message, header)) {
        if (header->cmsg_level != SOL_SOCKET || header->cmsg_type != SCM_RIGHTS ||
            header->cmsg_len < CMSG_LEN(0)) {
            unexpected = true;
            continue;
        }
        const auto count = (header->cmsg_len - CMSG_LEN(0)) / sizeof(int);
        for (std::size_t index = 0; index < count; ++index) {
            int value;
            std::memcpy(&value, CMSG_DATA(header) + index * sizeof(int), sizeof(value));
            if (++descriptor_count == 1)
                descriptor.reset(value);
            else
                ::close(value);
        }
    }
    if (received < 0)
        return std::unexpected(posix::errno_error("receive daemon startup handoff"));
    if (received == 0)
        return std::unexpected(
            TmuxError{TmuxErrorCode::closed, "startup intermediate closed without a packet"});
    if (received != 1 || unexpected || (message.msg_flags & (MSG_TRUNC | MSG_CTRUNC)) != 0)
        return std::unexpected(
            TmuxError{TmuxErrorCode::protocol, "invalid daemon startup handoff"});
    if (tag == 'P' && descriptor_count == 1) {
        if (auto normalized = normalize_startup_descriptor(descriptor); !normalized)
            return std::unexpected(normalized.error());
        return StartupPacket{std::move(descriptor)};
    }
    if (tag == 'R' && descriptor_count == 0)
        return StartupPacket{DaemonReady{}};
    return std::unexpected(TmuxError{TmuxErrorCode::protocol, "invalid daemon startup handoff"});
}

/** @brief Fork a short-lived owner that transfers a gated daemon's pidfd and forwards readiness. */
Result<OwnedFd> start_daemon(const ServerEndpoint &endpoint, int lock_descriptor,
                             int cancellation_descriptor, std::stop_token cancellation,
                             Clock::time_point startup_deadline,
                             Clock::time_point retirement_deadline) {
    std::array<int, 2> socket_descriptors{}, control_descriptors{}, ready_descriptors{},
        gate_descriptors{};
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0,
                     socket_descriptors.data()) < 0)
        return std::unexpected(posix::errno_error("create initial daemon connection"));
    OwnedFd client(socket_descriptors[0]), server(socket_descriptors[1]);
    if (::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0,
                     control_descriptors.data()) < 0)
        return std::unexpected(posix::errno_error("create daemon ownership channel"));
    OwnedFd control_parent(control_descriptors[0]), control_child(control_descriptors[1]);
    if (::pipe2(ready_descriptors.data(), O_CLOEXEC | O_NONBLOCK) < 0)
        return std::unexpected(posix::errno_error("create daemon readiness pipe"));
    OwnedFd ready_receiver(ready_descriptors[0]), ready_sender(ready_descriptors[1]);
    if (::pipe2(gate_descriptors.data(), O_CLOEXEC) < 0)
        return std::unexpected(posix::errno_error("create daemon execution gate"));
    OwnedFd gate_receiver(gate_descriptors[0]), gate_sender(gate_descriptors[1]);
    OwnedFd null_descriptor(::open("/dev/null", O_RDWR | O_CLOEXEC));
    if (null_descriptor.get() < 0)
        return std::unexpected(posix::errno_error("open daemon null device"));
    for (auto *descriptor : {&client, &server, &control_parent, &control_child, &ready_receiver,
                             &ready_sender, &gate_receiver, &gate_sender, &null_descriptor}) {
        if (auto normalized = normalize_startup_descriptor(*descriptor); !normalized)
            return std::unexpected(normalized.error());
    }
    auto inherited_server = duplicate_child_source(server.get());
    auto inherited_ready = duplicate_child_source(ready_sender.get());
    auto inherited_null = duplicate_child_source(null_descriptor.get());
    if (!inherited_server)
        return std::unexpected(inherited_server.error());
    if (!inherited_ready)
        return std::unexpected(inherited_ready.error());
    if (!inherited_null)
        return std::unexpected(inherited_null.error());
    std::array<std::string, 8> argument_values{"/proc/self/exe",      "serve",      "--socket",
                                               endpoint.socket_path,  "--ready-fd", "3",
                                               "--initial-client-fd", "4"};
    std::array<char *, 9> arguments{};
    for (std::size_t index = 0; index < argument_values.size(); ++index)
        arguments[index] = argument_values[index].data();
    std::vector<std::string> environment_values;
    for (auto **entry = ::environ; *entry; ++entry)
        environment_values.emplace_back(*entry);
    std::vector<char *> environment;
    environment.reserve(environment_values.size() + 1);
    for (auto &entry : environment_values)
        environment.push_back(entry.data());
    environment.push_back(nullptr);
    const auto lock_path = endpoint.socket_path + ".lock";
    if (auto active = check_startup(cancellation, startup_deadline); !active)
        return std::unexpected(active.error());
    if (auto safe = check_lock_identity(lock_descriptor, lock_path); !safe)
        return std::unexpected(safe.error());
    const DaemonLaunch launch{control_child.get(),
                              ready_receiver.get(),
                              inherited_ready->get(),
                              gate_receiver.get(),
                              gate_sender.get(),
                              inherited_server->get(),
                              inherited_null->get(),
                              lock_descriptor,
                              {control_parent.get(), client.get(), ready_sender.get(), server.get(),
                               null_descriptor.get()},
                              ::getpid(),
                              lock_path,
                              arguments.data(),
                              environment.data(),
                              retirement_deadline};
    const auto child = ::fork();
    if (child < 0)
        return std::unexpected(posix::errno_error("fork startup intermediate"));
    if (child == 0)
        run_startup_intermediate(launch);
    StartupIntermediate intermediate(child);
    UncommittedDaemon daemon;
    control_child.reset();
    server.reset();
    ready_receiver.reset();
    ready_sender.reset();
    gate_receiver.reset();
    gate_sender.reset();
    null_descriptor.reset();
    inherited_server->reset();
    inherited_ready->reset();
    inherited_null->reset();
    Result<void> started = intermediate.observe();
    bool received_pidfd = false;
    while (started) {
        auto ready = await_startup(control_parent.get(), cancellation_descriptor, cancellation,
                                   startup_deadline, intermediate.descriptor());
        if (!ready) {
            started = std::unexpected(ready.error());
            break;
        }
        if (*ready == StartupWake::child_exit) {
            started = std::unexpected(
                TmuxError{TmuxErrorCode::closed, "startup intermediate exited before readiness"});
            break;
        }
        auto packet = receive_startup_packet(control_parent.get());
        if (!packet) {
            started = std::unexpected(packet.error());
            break;
        }
        if (auto *descriptor = std::get_if<OwnedFd>(&*packet); descriptor && !received_pidfd) {
            daemon.adopt(std::move(*descriptor));
            received_pidfd = true;
            if (auto active = check_startup(cancellation, startup_deadline); !active) {
                started = std::unexpected(active.error());
                break;
            }
            if (auto safe = check_lock_identity(lock_descriptor, lock_path); !safe) {
                started = std::unexpected(safe.error());
                break;
            }
            if (::send(control_parent.get(), "G", 1, MSG_NOSIGNAL) != 1) {
                started = std::unexpected(posix::errno_error("release daemon execution gate"));
                break;
            }
        } else if (std::holds_alternative<DaemonReady>(*packet) && received_pidfd) {
            daemon.commit();
            if (auto collected = intermediate.collect(retirement_deadline); !collected)
                return std::unexpected(collected.error());
            return client;
        } else {
            started = std::unexpected(TmuxError{TmuxErrorCode::protocol,
                                                "daemon ownership handoff arrived out of order"});
        }
    }
    control_parent.reset();
    daemon.stop();
    if (auto collected = intermediate.collect(retirement_deadline - std::chrono::milliseconds(10));
        !collected) {
        if (auto retired = intermediate.retire(retirement_deadline); !retired)
            return std::unexpected(retired.error());
    }
    if (auto retired = daemon.await_exit(retirement_deadline); !retired)
        return std::unexpected(retired.error());
    return std::unexpected(started.error());
}
} // namespace

Result<OwnedFd> connect_or_start_server(const ServerEndpoint &endpoint, ServerStartPolicy policy,
                                        Clock::time_point deadline, std::stop_token cancellation) {
    deadline = std::min(deadline, Clock::now() + std::chrono::milliseconds(900));
    if (auto valid = resolve_server_endpoint(endpoint.socket_path); !valid)
        return std::unexpected(valid.error());
    if (auto active = check_startup(cancellation, deadline); !active)
        return std::unexpected(active.error());
    if (auto safe = check_default_directory(endpoint, false); !safe)
        return std::unexpected(safe.error());
    auto attempted = connect_existing(endpoint.socket_path, deadline);
    if (!attempted)
        return std::unexpected(attempted.error());
    if (auto *connected = std::get_if<OwnedFd>(&*attempted))
        return std::move(*connected);
    if (policy == ServerStartPolicy::never)
        return std::unexpected(
            TmuxError{TmuxErrorCode::not_found, "no server is accepting the selected socket"});
    const auto startup_deadline = deadline - std::chrono::milliseconds(50);
    if (auto active = check_startup(cancellation, startup_deadline); !active)
        return std::unexpected(active.error());
    if (auto safe = check_default_directory(endpoint, true); !safe)
        return std::unexpected(safe.error());
    OwnedFd cancellation_descriptor(::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK));
    if (cancellation_descriptor.get() < 0)
        return std::unexpected(posix::errno_error("create startup cancellation descriptor"));
    /** @brief Wake startup readiness without touching any server or terminal descriptor. */
    auto wake_startup = [descriptor = cancellation_descriptor.get()] {
        const std::uint64_t wake = 1;
        ssize_t written;
        do {
            written = ::write(descriptor, &wake, sizeof(wake));
        } while (written < 0 && errno == EINTR);
    };
    std::stop_callback stop(cancellation, std::move(wake_startup));
    auto lock = acquire_startup_lock(endpoint.socket_path + ".lock", cancellation_descriptor.get(),
                                     cancellation, startup_deadline);
    if (!lock)
        return std::unexpected(lock.error());
    attempted = connect_existing(endpoint.socket_path, startup_deadline);
    if (!attempted)
        return std::unexpected(attempted.error());
    if (auto *connected = std::get_if<OwnedFd>(&*attempted))
        return std::move(*connected);
    if (auto safe = remove_stale_endpoints(endpoint.socket_path, startup_deadline); !safe)
        return std::unexpected(safe.error());
    return start_daemon(endpoint, lock->get(), cancellation_descriptor.get(), cancellation,
                        startup_deadline, deadline);
}
} // namespace tmux_cxx
