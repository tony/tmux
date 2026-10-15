#include "server/server_command_queue.hpp"

#include "server/state.hpp"

namespace tmux_cxx {
commands::CommandQueue &ServerCommandQueue::borrow(Server &server) noexcept {
    return server.state_->command_queue;
}
} // namespace tmux_cxx
