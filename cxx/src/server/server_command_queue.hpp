#pragma once

#include "commands/command_queue.hpp"

namespace tmux_cxx {
class Server;
/** @brief Borrow server-owned command execution independently of any client connection. */
class ServerCommandQueue {
  public:
    /** @brief Borrow the server queue for one execution or readiness turn. */
    static commands::CommandQueue &borrow(Server &server) noexcept;
    /** @brief Advance server work and route startup and hook failures to their separate owners. */
    static std::optional<commands::CommandQueueEvent>
    advance_one(Server &server, const commands::CommandCatalog &catalog);
};
} // namespace tmux_cxx
