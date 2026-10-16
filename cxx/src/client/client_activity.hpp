#pragma once

#include <tmux_cxx/identity.hpp>

namespace tmux_cxx {
class Server;
/** @brief Order accepted client activity independently of entity identities and mutation revisions.
 */
class ClientActivity {
  public:
    /** @brief Record a surviving client's successful attachment, resumption, or consumed input. */
    static void record(Server &server, ClientId client) noexcept;
};
} // namespace tmux_cxx
