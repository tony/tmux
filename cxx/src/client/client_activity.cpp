#include "client/client_activity.hpp"

#include "client/client.hpp"
#include "server/state.hpp"

namespace tmux_cxx {
void ClientActivity::record(Server &server, ClientId client) noexcept {
    const auto entry = server.state_->clients.find(client);
    if (entry != server.state_->clients.end())
        entry->second->activity = ++server.state_->client_activity;
}
} // namespace tmux_cxx
