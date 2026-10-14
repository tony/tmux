#pragma once

#include "commands/command_queue.hpp"

namespace tmux_cxx {
class Server;
/** @brief Resolve server-owned command queues without retaining client entity pointers. */
class ClientCommandQueue {
  public:
    /** @brief Borrow a live client's queue until that client disconnects or the server shuts down.
     * @details The server thread must consume this borrow before removing clients. */
    static Result<std::reference_wrapper<commands::CommandQueue>> borrow(Server &server,
                                                                         ClientId client);
};
} // namespace tmux_cxx
