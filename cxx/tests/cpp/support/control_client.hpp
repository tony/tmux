#pragma once

#include <tmux_cxx/server/server.hpp>

namespace tmux_cxx::test {
/** @brief Attach one identified control client without allocating a terminal fixture. */
Result<ClientId> attached_control_client(Server &server, SessionId session);
} // namespace tmux_cxx::test
