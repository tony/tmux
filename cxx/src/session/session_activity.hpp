#pragma once

#include <tmux_cxx/identity.hpp>

namespace tmux_cxx {
class Server;
/** @brief Record session activity independently of entity mutation revisions. */
class SessionActivity {
  public:
    /** @brief Mark a surviving session after creation, attachment, accepted input, or resumption.
     */
    static void record(Server &server, SessionId session) noexcept;
};
} // namespace tmux_cxx
