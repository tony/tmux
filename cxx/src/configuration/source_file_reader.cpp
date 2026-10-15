#include "configuration/source_file_reader.hpp"

#include "platform/posix/owned_fd.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <climits>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <limits>
#include <map>
#include <new>
#include <poll.h>
#include <spawn.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utility>
#include <variant>

extern char **environ; ///< Process environment forwarded to the isolated C++ helper.

namespace tmux_cxx::configuration {
namespace {
inline constexpr int helper_descriptor = 3; ///< Sole inherited descriptor used by the reader role.
inline constexpr std::size_t helper_chunk_size = 16384; ///< Bounded helper transfer chunk.
inline constexpr std::size_t helper_turn_byte_limit =
    65536; ///< Local bytes consumed per ready turn.

/** @brief Translate filesystem errno without hiding missing files or bounded acquisition failure.
 */
TmuxErrorCode source_error_code(int error) noexcept {
    if (error == ENOENT)
        return TmuxErrorCode::not_found;
    if (error == EFBIG)
        return TmuxErrorCode::backpressure;
    return TmuxErrorCode::io;
}

/** @brief Reject paths that cannot fit the owned source-file request contract. */
Result<void> validate_source_path(std::string_view path) {
    if (path.empty() || path.size() > 4096 || path.find('\0') != path.npos)
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "source path requires 1..4096 bytes without NUL"});
    return {};
}

/** @brief Own initialized spawn actions and signal attributes until the helper launches. */
struct SourceSpawnSetup {
    /** @brief Initialize isolated helper descriptor actions and reset its inherited signal mask. */
    SourceSpawnSetup() noexcept {
        error = ::posix_spawn_file_actions_init(&actions);
        if (error != 0)
            return;
        actions_ready = true;
        error = ::posix_spawnattr_init(&attributes);
        if (error != 0)
            return;
        attributes_ready = true;
        sigset_t mask;
        ::sigemptyset(&mask);
        error = ::posix_spawnattr_setsigmask(&attributes, &mask);
        if (error != 0)
            return;
        for (const auto signal : {SIGTERM, SIGINT, SIGHUP, SIGCHLD, SIGPIPE})
            ::sigaddset(&mask, signal);
        error = ::posix_spawnattr_setsigdefault(&attributes, &mask);
        if (error == 0)
            error = ::posix_spawnattr_setflags(&attributes,
                                               POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
    }
    /** @brief Release only spawn structures that initialized successfully. */
    ~SourceSpawnSetup() noexcept {
        if (attributes_ready)
            ::posix_spawnattr_destroy(&attributes);
        if (actions_ready)
            ::posix_spawn_file_actions_destroy(&actions);
    }
    /** @brief Prevent duplicating initialized spawn action and attribute ownership. */
    SourceSpawnSetup(const SourceSpawnSetup &) = delete;
    /** @brief Prevent replacing initialized spawn structures through assignment. */
    SourceSpawnSetup &operator=(const SourceSpawnSetup &) = delete;
    posix_spawn_file_actions_t actions{}; ///< Descriptor actions owned through helper launch.
    posix_spawnattr_t attributes{};       ///< Signal attributes owned through helper launch.
    int error = 0; ///< First initialization error, represented without cleanup-time allocation.
    bool actions_ready = false;    ///< Descriptor action storage initialized successfully.
    bool attributes_ready = false; ///< Signal attribute storage initialized successfully.
};

/** @brief Write one helper record completely, allowing only the isolated process to block. */
bool write_helper_bytes(int descriptor, const char *bytes, std::size_t size) noexcept {
    while (size != 0) {
        const auto written = ::write(descriptor, bytes, size);
        if (written < 0 && errno == EINTR)
            continue;
        if (written <= 0)
            return false;
        const auto count = static_cast<std::size_t>(written);
        bytes += count;
        size -= count;
    }
    return true;
}
} // namespace

/** @brief Share bounded completion data while the reader separately owns transport retirement. */
struct SourceFileRead::State {
    std::string path;  ///< Owned path retained for source-qualified acquisition errors.
    std::string bytes; ///< Bounded acquired bytes, moved to the consumer exactly once.
    TmuxErrorCode failure = TmuxErrorCode::none; ///< First failure, never replaced by late DONE.
    int error_number = 0;  ///< Filesystem errno, or zero for domain cancellation and limits.
    bool complete = false; ///< Terminal result is available independently of resource retirement.
    bool consumed = false; ///< Terminal success or failure has transferred to its only consumer.
    bool canceled = false; ///< Lease disposal requires transport or helper cancellation.
};

SourceFileRead::~SourceFileRead() { cancel(); }
SourceFileRead::SourceFileRead(SourceFileRead &&other) noexcept : state_(std::move(other.state_)) {}
SourceFileRead &SourceFileRead::operator=(SourceFileRead &&other) noexcept {
    if (this != &other) {
        cancel();
        state_ = std::move(other.state_);
    }
    return *this;
}
Result<std::optional<std::string>> SourceFileRead::take() {
    if (!state_ || state_->consumed)
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "source-file result is absent or already consumed"});
    if (!state_->complete)
        return std::optional<std::string>{};
    if (state_->failure != TmuxErrorCode::none) {
        std::string reason;
        if (state_->error_number != 0)
            reason = std::strerror(state_->error_number);
        else if (state_->failure == TmuxErrorCode::cancelled)
            reason = "source-file read canceled";
        else if (state_->failure == TmuxErrorCode::closed)
            reason = "source-file reader closed";
        else
            reason = "source file exceeds the 1 MiB acquisition limit";
        TmuxError error{state_->failure, state_->path + ": " + reason};
        state_->consumed = true;
        return std::unexpected(std::move(error));
    }
    auto bytes = std::optional<std::string>{std::move(state_->bytes)};
    state_->consumed = true;
    return bytes;
}
void SourceFileRead::cancel() noexcept {
    if (!state_ || state_->consumed)
        return;
    state_->canceled = true;
    if (state_->failure == TmuxErrorCode::none)
        state_->failure = TmuxErrorCode::cancelled;
    state_->complete = true;
    std::string{}.swap(state_->bytes);
}

/** @brief Own concrete client streams and local processes independently of result leases. */
struct SourceFileReader::Impl {
    /** @brief Retain a local helper's pipe, exit evidence, and bounded private record parser. */
    struct Local {
        posix::OwnedFd pipe;       ///< Nonblocking parent read end of the helper's result pipe.
        posix::OwnedFd pidfd;      ///< Stable owned child-exit and cancellation descriptor.
        pid_t child = -1;          ///< Direct child retained until nonblocking collection.
        std::optional<int> status; ///< Collected helper wait status, never inferred from pipe EOF.
        std::array<std::uint32_t, 2> header{}; ///< Private record: errno followed by byte count.
        std::size_t header_bytes = 0;   ///< Header bytes received across readiness boundaries.
        std::size_t expected_bytes = 0; ///< Validated body length from the complete header.
        bool eof = false;       ///< Result pipe has closed or cancellation has discarded its data.
        bool stop_sent = false; ///< Forced termination has already been requested.
    };
    /** @brief Retain client acquisition until OPEN, cancellation, and final DONE retirement. */
    struct Remote {
        ClientId client;     ///< Only this client may satisfy the acquisition through its adapter.
        bool standard_input; ///< Adapter requests stdin instead of opening the supplied path.
        bool opened = false; ///< OPEN ownership has transferred exactly once to the adapter.
        bool done = false;   ///< Peer DONE or connection closure retired the transport obligation.
    };
    /** @brief Keep completion state alive until transport and consumer ownership both retire. */
    struct Entry {
        std::shared_ptr<SourceFileRead::State> state; ///< Shared result, without server borrows.
        std::variant<Local, Remote>
            route; ///< Concrete acquisition resource and cleanup obligation.
    };

    /** @brief Preserve the first error and release unusable buffered bytes without throwing. */
    static void fail(SourceFileRead::State &state, TmuxErrorCode code, int error = 0) noexcept {
        if (state.failure == TmuxErrorCode::none) {
            state.failure = code;
            state.error_number = error;
        }
        std::string{}.swap(state.bytes);
    }
    /** @brief Stop only the owned direct helper, retaining collection ownership until it exits. */
    static void stop(Local &local) noexcept {
        local.pipe.reset();
        local.eof = true;
        if (local.child < 0 || local.stop_sent)
            return;
        if (local.pidfd.get() >= 0)
            (void)::syscall(SYS_pidfd_send_signal, local.pidfd.get(), SIGKILL, nullptr, 0);
        else
            (void)::kill(local.child, SIGKILL);
        local.stop_sent = true;
    }
    /** @brief Collect only this direct helper and retain missing or failed exit evidence honestly.
     */
    static void reap(Local &local, SourceFileRead::State &state) noexcept {
        if (local.child < 0)
            return;
        int status = 0;
        pid_t reaped;
        do {
            reaped = ::waitpid(local.child, &status, WNOHANG);
        } while (reaped < 0 && errno == EINTR);
        if (reaped == local.child) {
            local.status = status;
            local.child = -1;
            local.pidfd.reset();
        } else if (reaped < 0 && errno == ECHILD) {
            fail(state, TmuxErrorCode::io, ECHILD);
            local.child = -1;
            local.pidfd.reset();
        }
    }
    /** @brief Complete local acquisition only after pipe closure and collected helper exit. */
    static void complete(Local &local, SourceFileRead::State &state) noexcept {
        if (!local.eof || local.child >= 0)
            return;
        if (!state.complete) {
            if (local.header_bytes != sizeof(local.header) ||
                state.bytes.size() != local.expected_bytes || !local.status ||
                !WIFEXITED(*local.status) || WEXITSTATUS(*local.status) != 0)
                fail(state, TmuxErrorCode::io, EIO);
            state.complete = true;
        }
    }
    /** @brief Retire canceled routes and consumed results while preserving unreaped child slots. */
    void collect() noexcept {
        for (auto entry = entries.begin(); entry != entries.end();) {
            auto &state = *entry->second.state;
            bool removable = false;
            if (auto *local = std::get_if<Local>(&entry->second.route)) {
                if (state.canceled)
                    stop(*local);
                reap(*local, state);
                complete(*local, state);
                removable =
                    local->child < 0 && local->eof && (closed || state.canceled || state.consumed);
            } else {
                const auto &remote = std::get<Remote>(entry->second.route);
                removable =
                    (!remote.opened || remote.done) && (closed || state.canceled || state.consumed);
            }
            if (removable)
                entry = entries.erase(entry);
            else
                ++entry;
        }
    }
    /** @brief Decode bounded local records without letting allocation escape readiness handling. */
    static void receive(Local &local, SourceFileRead::State &state) noexcept {
        std::array<char, helper_chunk_size> bytes{};
        std::size_t budget = helper_turn_byte_limit;
        while (local.pipe.get() >= 0 && budget != 0) {
            const auto received =
                ::read(local.pipe.get(), bytes.data(), std::min(bytes.size(), budget));
            if (received < 0 && errno == EINTR)
                continue;
            if (received < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
                break;
            if (received <= 0) {
                if (received < 0)
                    fail(state, TmuxErrorCode::io, errno);
                local.pipe.reset();
                local.eof = true;
                break;
            }
            const auto count = static_cast<std::size_t>(received);
            budget -= count;
            std::size_t offset = 0;
            if (local.header_bytes < sizeof(local.header)) {
                const auto copied = std::min(count, sizeof(local.header) - local.header_bytes);
                std::memcpy(reinterpret_cast<char *>(local.header.data()) + local.header_bytes,
                            bytes.data(), copied);
                local.header_bytes += copied;
                offset = copied;
                if (local.header_bytes < sizeof(local.header))
                    continue;
                if (local.header[0] > static_cast<std::uint32_t>(INT_MAX) ||
                    local.header[1] > source_file_byte_limit ||
                    (local.header[0] != 0 && local.header[1] != 0)) {
                    fail(state, TmuxErrorCode::io, EPROTO);
                    stop(local);
                    break;
                }
                local.expected_bytes = local.header[1];
                if (local.header[0] != 0) {
                    const auto error = static_cast<int>(local.header[0]);
                    fail(state, source_error_code(error), error);
                }
            }
            const auto body_size = count - offset;
            if (body_size > local.expected_bytes - state.bytes.size()) {
                fail(state, TmuxErrorCode::io, EPROTO);
                stop(local);
                break;
            }
            try {
                state.bytes.append(bytes.data() + offset, body_size);
            } catch (...) {
                fail(state, TmuxErrorCode::io, ENOMEM);
                stop(local);
                break;
            }
        }
    }
    std::string helper_executable; ///< Configured same-product executable for local isolation.
    std::map<SourceFileReadId, Entry> entries; ///< Bounded resources awaiting complete retirement.
    std::uint64_t next_identity = 1; ///< Monotonic read identity, never reused after cancellation.
    bool closed = false;             ///< No further acquisition may enter this owner.
};

SourceFileReader::SourceFileReader(std::string helper_executable)
    : impl_(std::make_unique<Impl>()) {
    impl_->helper_executable = std::move(helper_executable);
}
SourceFileReader::~SourceFileReader() {
    close();
    advance();
}
Result<void> SourceFileReader::set_helper_executable(std::string executable) {
    if (impl_->closed)
        return std::unexpected(TmuxError{TmuxErrorCode::closed, "source-file reader closed"});
    if (auto valid = validate_source_path(executable); !valid)
        return valid;
    impl_->helper_executable = std::move(executable);
    return {};
}
Result<SourceFileRead> SourceFileReader::read_client(ClientId client, std::string path,
                                                     bool standard_input) {
    if (impl_->closed)
        return std::unexpected(TmuxError{TmuxErrorCode::closed, "source-file reader closed"});
    if (client.value == 0)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "source read requires a client"});
    if (auto valid = validate_source_path(path); !valid)
        return std::unexpected(valid.error());
    advance();
    if (impl_->entries.size() >= source_file_read_limit ||
        impl_->next_identity == std::numeric_limits<std::uint64_t>::max())
        return std::unexpected(
            TmuxError{TmuxErrorCode::backpressure, "source-file reader is full"});
    auto state = std::make_shared<SourceFileRead::State>();
    state->path = std::move(path);
    const SourceFileReadId id{impl_->next_identity++};
    impl_->entries.emplace(id, Impl::Entry{state, Impl::Remote{client, standard_input}});
    return SourceFileRead{std::move(state)};
}
Result<SourceFileRead> SourceFileReader::read_local(std::string path) {
    if (impl_->closed)
        return std::unexpected(TmuxError{TmuxErrorCode::closed, "source-file reader closed"});
    if (auto valid = validate_source_path(path); !valid)
        return std::unexpected(valid.error());
    if (auto valid = validate_source_path(impl_->helper_executable); !valid)
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "local source read requires a helper executable"});
    advance();
    if (impl_->entries.size() >= source_file_read_limit ||
        impl_->next_identity == std::numeric_limits<std::uint64_t>::max())
        return std::unexpected(
            TmuxError{TmuxErrorCode::backpressure, "source-file reader is full"});
    std::array<int, 2> descriptors{};
    if (::pipe2(descriptors.data(), O_CLOEXEC) < 0)
        return std::unexpected(TmuxError{TmuxErrorCode::io, std::strerror(errno)});
    posix::OwnedFd receiver(descriptors[0]);
    posix::OwnedFd sender(descriptors[1]);
    if (::fcntl(receiver.get(), F_SETFL, O_NONBLOCK) < 0)
        return std::unexpected(TmuxError{TmuxErrorCode::io, std::strerror(errno)});
    SourceSpawnSetup setup;
    if (setup.error == 0)
        setup.error =
            ::posix_spawn_file_actions_adddup2(&setup.actions, sender.get(), helper_descriptor);
    for (int descriptor = 0; descriptor < helper_descriptor && setup.error == 0; ++descriptor)
        setup.error = ::posix_spawn_file_actions_addclose(&setup.actions, descriptor);
    if (setup.error == 0)
        setup.error =
            ::posix_spawn_file_actions_addclosefrom_np(&setup.actions, helper_descriptor + 1);
    if (setup.error != 0)
        return std::unexpected(TmuxError{TmuxErrorCode::io, std::strerror(setup.error)});
    auto state = std::make_shared<SourceFileRead::State>();
    state->path = std::move(path);
    const SourceFileReadId id{impl_->next_identity++};
    Impl::Local route;
    route.pipe = std::move(receiver);
    const auto [entry, inserted] = impl_->entries.emplace(id, Impl::Entry{state, std::move(route)});
    (void)inserted;
    auto &local = std::get<Impl::Local>(entry->second.route);
    std::array<char *, 6> arguments{impl_->helper_executable.data(),
                                    const_cast<char *>("read-source-file"),
                                    const_cast<char *>("--descriptor"),
                                    const_cast<char *>("3"),
                                    state->path.data(),
                                    nullptr};
    const auto spawned =
        ::posix_spawn(&local.child, impl_->helper_executable.c_str(), &setup.actions,
                      &setup.attributes, arguments.data(), ::environ);
    if (spawned != 0) {
        impl_->entries.erase(entry);
        return std::unexpected(TmuxError{TmuxErrorCode::io, std::strerror(spawned)});
    }
    local.pidfd.reset(static_cast<int>(::syscall(SYS_pidfd_open, local.child, 0)));
    if (local.pidfd.get() < 0) {
        const auto error = errno;
        state->canceled = true;
        Impl::stop(local);
        advance();
        return std::unexpected(TmuxError{TmuxErrorCode::io, std::strerror(error)});
    }
    return SourceFileRead{std::move(state)};
}
std::vector<ClientSourceFileRead> SourceFileReader::pending_client_reads(ClientId client,
                                                                         std::size_t max_count) {
    advance();
    std::vector<ClientSourceFileRead> requests;
    requests.reserve(std::min(max_count, impl_->entries.size()));
    for (const auto &[id, entry] : impl_->entries) {
        const auto *remote = std::get_if<Impl::Remote>(&entry.route);
        if (requests.size() == max_count)
            break;
        if (remote && remote->client == client && !remote->opened && !remote->done &&
            !entry.state->complete)
            requests.push_back({id, entry.state->path, remote->standard_input});
    }
    for (const auto &request : requests)
        std::get<Impl::Remote>(impl_->entries.at(request.id).route).opened = true;
    return requests;
}
bool SourceFileReader::cancelled(SourceFileReadId id) const noexcept {
    const auto entry = impl_->entries.find(id);
    return entry == impl_->entries.end() || entry->second.state->canceled ||
           entry->second.state->failure != TmuxErrorCode::none;
}
Result<void> SourceFileReader::append(SourceFileReadId id, std::string_view bytes) {
    const auto entry = impl_->entries.find(id);
    if (entry == impl_->entries.end())
        return {};
    auto *remote = std::get_if<Impl::Remote>(&entry->second.route);
    if (!remote)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "client data targets a local read"});
    auto &state = *entry->second.state;
    if (state.complete || remote->done)
        return {};
    if (bytes.size() > source_file_byte_limit - state.bytes.size()) {
        Impl::fail(state, TmuxErrorCode::backpressure);
        state.complete = true;
        return std::unexpected(TmuxError{TmuxErrorCode::backpressure,
                                         "source file exceeds the 1 MiB acquisition limit"});
    }
    try {
        state.bytes.append(bytes);
    } catch (const std::bad_alloc &) {
        Impl::fail(state, TmuxErrorCode::io, ENOMEM);
        state.complete = true;
        return std::unexpected(TmuxError{TmuxErrorCode::io, "source-file allocation failed"});
    }
    return {};
}
Result<void> SourceFileReader::finish(SourceFileReadId id, int error) {
    const auto entry = impl_->entries.find(id);
    if (entry == impl_->entries.end())
        return {};
    auto *remote = std::get_if<Impl::Remote>(&entry->second.route);
    if (!remote)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "client completion targets a local read"});
    if (error < 0)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "negative source-read errno"});
    auto &state = *entry->second.state;
    if (error != 0)
        Impl::fail(state, source_error_code(error), error);
    remote->done = true;
    state.complete = true;
    advance();
    return {};
}
void SourceFileReader::cancel_client(ClientId client) noexcept {
    for (auto &[id, entry] : impl_->entries) {
        (void)id;
        if (auto *remote = std::get_if<Impl::Remote>(&entry.route);
            remote && remote->client == client) {
            if (!entry.state->complete)
                Impl::fail(*entry.state, TmuxErrorCode::closed);
            entry.state->complete = true;
            entry.state->canceled = true;
            remote->done = true;
        }
    }
    advance();
}
void SourceFileReader::advance() noexcept { impl_->collect(); }
std::vector<SourceFileReadiness> SourceFileReader::readiness_routes() const {
    std::vector<SourceFileReadiness> routes;
    routes.reserve(impl_->entries.size() * 2);
    for (const auto &[id, entry] : impl_->entries) {
        if (const auto *local = std::get_if<Impl::Local>(&entry.route)) {
            if (local->pipe.get() >= 0)
                routes.push_back({id, local->pipe.get(), POLLIN});
            if (local->pidfd.get() >= 0)
                routes.push_back({id, local->pidfd.get(), POLLIN});
        }
    }
    return routes;
}
void SourceFileReader::advance_ready(SourceFileReadId id, short events) noexcept {
    const auto entry = impl_->entries.find(id);
    if (entry != impl_->entries.end()) {
        if (auto *local = std::get_if<Impl::Local>(&entry->second.route)) {
            if ((events & (POLLIN | POLLHUP | POLLERR | POLLNVAL)) != 0)
                Impl::receive(*local, *entry->second.state);
        }
    }
    advance();
}
void SourceFileReader::close() noexcept {
    impl_->closed = true;
    for (auto &[id, entry] : impl_->entries) {
        (void)id;
        if (!entry.state->complete)
            Impl::fail(*entry.state, TmuxErrorCode::closed);
        entry.state->complete = true;
        if (auto *local = std::get_if<Impl::Local>(&entry.route))
            Impl::stop(*local);
        else
            std::get<Impl::Remote>(entry.route).done = true;
    }
    advance();
}
bool SourceFileReader::drained() const noexcept { return impl_->entries.empty(); }

int run_source_file_read_helper(int descriptor, std::string_view path) noexcept {
    posix::OwnedFd destination(descriptor);
    std::string bytes;
    int error = 0;
    try {
        std::string source(path);
        posix::OwnedFd input(::open(source.c_str(), O_RDONLY | O_CLOEXEC));
        if (input.get() < 0) {
            error = errno;
        } else {
            std::array<char, helper_chunk_size> chunk{};
            for (;;) {
                const auto received = ::read(input.get(), chunk.data(), chunk.size());
                if (received < 0 && errno == EINTR)
                    continue;
                if (received < 0) {
                    error = errno;
                    break;
                }
                if (received == 0)
                    break;
                const auto count = static_cast<std::size_t>(received);
                if (count > source_file_byte_limit - bytes.size()) {
                    error = EFBIG;
                    break;
                }
                bytes.append(chunk.data(), count);
            }
        }
    } catch (const std::bad_alloc &) {
        error = ENOMEM;
    } catch (...) {
        error = EIO;
    }
    if (error != 0)
        bytes.clear();
    const std::array<std::uint32_t, 2> header{static_cast<std::uint32_t>(error),
                                              static_cast<std::uint32_t>(bytes.size())};
    if (!write_helper_bytes(destination.get(), reinterpret_cast<const char *>(header.data()),
                            sizeof(header)))
        return 1;
    return write_helper_bytes(destination.get(), bytes.data(), bytes.size()) ? 0 : 1;
}
} // namespace tmux_cxx::configuration
