#pragma once

#include <tmux_cxx/identity.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <optional>
#include <string_view>

namespace tmux_cxx {
/** @brief Execution-time default selection for attachment. */
inline constexpr std::string_view session_attachment_support =
    "omitted attachment targets prefer the invoking session, then unattached sessions, activity, "
    "and name";

class Server;
/** @brief Resolve session defaults from live attachment and activity without changing selection. */
class SessionSelection {
  public:
    /** @brief Prefer the invoking client's session, then unattached sessions, activity, and name.
     */
    static Result<SessionId> attachment_target(const Server &server,
                                               std::optional<ClientId> client = std::nullopt);
    /** @brief Choose the most recently active session, optionally containing one window, breaking
     * ties by name. */
    static Result<SessionId> most_recent(const Server &server,
                                         std::optional<WindowId> containing_window = std::nullopt);
};
} // namespace tmux_cxx
