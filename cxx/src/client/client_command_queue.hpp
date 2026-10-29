#pragma once

#include "commands/command_queue.hpp"

namespace tmux_cxx {
class Server;
namespace key_table {
struct KeyBindingInvocation;
enum class KeyBindingEffect;
} // namespace key_table
/** @brief Resolve server-owned command queues without retaining client entity pointers. */
class ClientCommandQueue {
  public:
    /** @brief Borrow a live client's queue until that client disconnects or the server shuts down.
     * @details The server thread must consume this borrow before removing clients. */
    static Result<std::reference_wrapper<commands::CommandQueue>> borrow(Server &server,
                                                                         ClientId client);
    /** @brief Admit one key's retained definitions and hold suffix input through every descendant.
     * @details Backpressure is retryable only before admission; empty lists consume the key.
     */
    static Result<key_table::KeyBindingEffect>
    enqueue_key_commands(key_table::KeyBindingInvocation &invocation,
                         const commands::CommandList &list);
    /** @brief Prepare registered key arguments before admitting their command group. */
    static Result<key_table::KeyBindingEffect>
    enqueue_key_commands(key_table::KeyBindingInvocation &invocation,
                         std::span<const std::string> arguments);
};
} // namespace tmux_cxx
