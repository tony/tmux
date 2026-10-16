#include "configuration/server_startup_configuration.hpp"

#include "client/client.hpp"
#include "server/state.hpp"
#include <tmux_cxx/protocol/tmux/protocol_quirk.hpp>

namespace tmux_cxx {
configuration::StartupConfiguration &ServerStartupConfiguration::borrow(Server &server) noexcept {
    return server.state_->startup_configuration;
}
const configuration::StartupConfiguration &
ServerStartupConfiguration::borrow(const Server &server) noexcept {
    return server.state_->startup_configuration;
}
Result<void> ServerStartupConfiguration::begin(Server &server,
                                               const commands::CommandCatalog &catalog) {
    if (server.state_->shutdown_attempted)
        return std::unexpected(TmuxError{TmuxErrorCode::closed, "server is shutting down"});
    return server.state_->startup_configuration.begin(server.state_->command_queue, catalog,
                                                      std::nullopt);
}
Result<void> ServerStartupConfiguration::begin_stock(
    Server &server, const commands::CommandCatalog &catalog, ClientId initial_client,
    protocol::tmux::StockConnectionCompatibility &compatibility) {
    if (server.state_->shutdown_attempted)
        return std::unexpected(TmuxError{TmuxErrorCode::closed, "server is shutting down"});
    auto &startup = server.state_->startup_configuration;
    if (startup.started() || startup.finished())
        return {};
    const auto client = server.state_->clients.find(initial_client);
    if (client == server.state_->clients.end() || !client->second->stock_identification_complete ||
        !client->second->stock_compatibility)
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "startup requires an identified stock client"});
    auto recorded = *client->second->stock_compatibility;
    if (server.state_->clients.begin()->first != initial_client &&
        !protocol::tmux::activate_protocol_quirk(
            recorded, protocol::tmux::ProtocolQuirk::first_identified_client_starts_configuration))
        return std::unexpected(TmuxError{TmuxErrorCode::unsupported,
                                         "connection policy rejects startup client ordering"});
    auto admitted = recorded;
    if (auto started = startup.begin(server.state_->command_queue, catalog, initial_client);
        !started)
        return started;
    client->second->stock_compatibility = std::move(recorded);
    compatibility = std::move(admitted);
    return {};
}
} // namespace tmux_cxx
