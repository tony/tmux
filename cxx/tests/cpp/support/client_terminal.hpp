#pragma once

#include "client/stock_client_lifecycle.hpp"
#include "platform/posix/owned_fd.hpp"

#include <tmux_cxx/protocol/tmux/compatibility_policy.hpp>
#include <tmux_cxx/server/server.hpp>

#include <fcntl.h>
#include <pty.h>
#include <unistd.h>
#include <utility>

namespace tmux_cxx::test {
/** @brief Retain the peer of one real attached terminal until its fixture finishes. */
struct AttachedTerminal {
    ClientId client;       ///< Server-owned ordinary client using the slave.
    posix::OwnedFd master; ///< Owned peer keeping the terminal route alive.
};

/** @brief Identify and attach an owned PTY without borrowing the user's terminal. */
inline Result<AttachedTerminal> attach_terminal(Server &server, SessionId session) {
    int master = -1;
    int slave = -1;
    winsize size{8, 40, 0, 0};
    if (::openpty(&master, &slave, nullptr, nullptr, &size) < 0)
        return std::unexpected(TmuxError{TmuxErrorCode::io, "cannot open fixture terminal"});
    posix::OwnedFd master_owner(master);
    posix::OwnedFd slave_owner(slave);
    if (::fcntl(master, F_SETFD, FD_CLOEXEC) < 0 || ::fcntl(slave, F_SETFD, FD_CLOEXEC) < 0)
        return std::unexpected(TmuxError{TmuxErrorCode::io, "cannot isolate fixture terminal"});
    const auto client = StockClientLifecycle::accept(server);
    if (!client)
        return std::unexpected(client.error());
    auto compatibility = protocol::tmux::TmuxCompatibilityPolicy{}.assess(
        protocol::tmux::modern_profile,
        protocol::tmux::ProtocolDirection::stock_client_to_cxx_server,
        protocol::tmux::ConnectionMode::interactive);
    if (auto identified = StockClientLifecycle::identify_terminal(
            server, *client, posix::OwnedFd(::fcntl(slave, F_DUPFD_CLOEXEC, 0)),
            posix::OwnedFd(::fcntl(slave, F_DUPFD_CLOEXEC, 0)), std::move(compatibility));
        !identified)
        return std::unexpected(identified.error());
    if (auto attached = server.attach_client(*client, session); !attached)
        return std::unexpected(attached.error());
    return AttachedTerminal{*client, std::move(master_owner)};
}
} // namespace tmux_cxx::test
