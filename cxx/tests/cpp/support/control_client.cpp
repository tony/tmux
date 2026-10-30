#include "control_client.hpp"

#include "client/stock_client_lifecycle.hpp"
#include <tmux_cxx/protocol/tmux/compatibility_policy.hpp>

#include <utility>

namespace tmux_cxx::test {
Result<ClientId> attached_control_client(Server &server, SessionId session) {
    const auto client = StockClientLifecycle::accept(server);
    if (!client)
        return std::unexpected(client.error());
    auto compatibility = protocol::tmux::TmuxCompatibilityPolicy{}.assess(
        protocol::tmux::legacy_profile,
        protocol::tmux::ProtocolDirection::stock_client_to_cxx_server,
        protocol::tmux::ConnectionMode::control);
    const auto identified =
        StockClientLifecycle::identify_command(server, *client, std::move(compatibility));
    if (!identified)
        return std::unexpected(identified.error());
    const auto attached = server.attach_client(*client, session);
    if (!attached)
        return std::unexpected(attached.error());
    return *client;
}
} // namespace tmux_cxx::test
