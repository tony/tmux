#pragma once

#include "commands/command_context.hpp"

namespace tmux_cxx {
class Server;
struct Client;
/** @brief Resolve an ordinary terminal for a default command prompt without changing attachment. */
class PromptClientSelection {
  public:
    /** @brief Prefer the invoking terminal, then eligible session/client activity; reject stale
     * invoking identities.
     * @details Requires complete identification and a live, active terminal attachment; omits
     * environment and TTY inference.
     */
    static Result<ClientId> resolve(const Server &server, const commands::CommandContext &context);
    /** @brief Reject missing identities and clients without an identified, live ordinary
     * attachment. */
    static Result<void> require_eligible(const Server &server, ClientId client);

  private:
    /** @brief Check the same live terminal conditions for explicit and activity-selected clients.
     */
    static bool eligible(const Server &server, const Client &client);
};
} // namespace tmux_cxx
