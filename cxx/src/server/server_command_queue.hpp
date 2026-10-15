#pragma once

#include "commands/command_queue.hpp"

namespace tmux_cxx {
class Server;
/** @brief Borrow server-owned command execution independently of any client connection. */
class ServerCommandQueue {
  public:
    /** @brief Borrow the server queue for one execution or readiness turn. */
    static commands::CommandQueue &borrow(Server &server) noexcept;
};
} // namespace tmux_cxx
