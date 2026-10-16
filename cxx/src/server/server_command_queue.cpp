#include "server/server_command_queue.hpp"

#include "hook/server_hook_events.hpp"
#include "server/state.hpp"

namespace tmux_cxx {
commands::CommandQueue &ServerCommandQueue::borrow(Server &server) noexcept {
    return server.state_->command_queue;
}

std::optional<commands::CommandQueueEvent>
ServerCommandQueue::advance_one(Server &server, const commands::CommandCatalog &catalog) {
    auto event = borrow(server).advance_one(server, &catalog);
    if (event) {
        server.state_->startup_configuration.observe(*event);
        ServerHookEvents::observe(server, *event);
    }
    return event;
}
} // namespace tmux_cxx
