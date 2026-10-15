#pragma once

#include <tmux_cxx/identity.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <optional>

namespace tmux_cxx {
class Server;
/** @brief Resolve session defaults from live attachment and activity without changing selection. */
class SessionSelection {
  public:
    /** @brief Prefer the invoking client's session, then unattached sessions, activity, and name.
     */
    static Result<SessionId> attachment_target(const Server &server,
                                               std::optional<ClientId> client = std::nullopt);
    /** @brief Choose the most recently active session, breaking ties by name. */
    static Result<SessionId> most_recent(const Server &server);
};
} // namespace tmux_cxx
