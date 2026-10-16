#include "client/client_command_queue.hpp"

#include "client/client.hpp"
#include "server/state.hpp"

namespace tmux_cxx {
Result<std::reference_wrapper<commands::CommandQueue>> ClientCommandQueue::borrow(Server &server,
                                                                                  ClientId client) {
    const auto entry = server.state_->clients.find(client);
    if (entry == server.state_->clients.end()) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client no longer exists"});
    }
    return std::ref(*entry->second->command_queue_);
}
} // namespace tmux_cxx
