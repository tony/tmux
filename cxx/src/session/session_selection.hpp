#pragma once

#include <tmux_cxx/identity.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <optional>

namespace tmux_cxx {
class Server;
/** @brief Resolve default attachment from current client selection and live session activity. */
class SessionSelection {
  public:
    /** @brief Prefer the invoking client's session, then unattached sessions, activity, and name.
     */
    static Result<SessionId> default_target(const Server &server,
                                            std::optional<ClientId> client = std::nullopt);
};
} // namespace tmux_cxx
