#pragma once

#include "commands/command_context.hpp"

#include <string_view>

namespace tmux_cxx {
class Server;
struct Client;
/** @brief Select an attached command client by invoking identity, session, and client activity. */
class AttachedClientSelection {
  public:
    /** @brief Prefer the invoking attached client, then recent session and client activity. */
    static Result<ClientId> resolve(const Server &server, const commands::CommandContext &context);
    /** @brief Resolve one exact attached terminal path, accepting its /dev/ abbreviation and
     * trailing colon. */
    static Result<ClientId> resolve_target(const Server &server, std::string_view target);
    /** @brief Apply command-client selection only to identified, live ordinary terminals. */
    static Result<ClientId> resolve_terminal(const Server &server,
                                             const commands::CommandContext &context);
    /** @brief Reject missing identities and clients without an identified, live ordinary
     * attachment. */
    static Result<void> require_terminal(const Server &server, ClientId client);

  private:
    /** @brief Require a live identified attachment, optionally restricted to an active terminal. */
    static bool eligible(const Server &server, const Client &client, bool terminal_only);
    /** @brief Apply one attachment predicate consistently to invoking and activity-selected
     * clients. */
    static Result<ClientId> resolve(const Server &server, const commands::CommandContext &context,
                                    bool terminal_only);
};
} // namespace tmux_cxx
