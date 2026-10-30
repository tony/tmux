#include "client/stock_client_lifecycle.hpp"
#include "client/client_activity.hpp"

#include "client/client.hpp"
#include "server/state.hpp"
#include "session/session_activity.hpp"
#include <tmux_cxx/protocol/tmux/protocol_quirk.hpp>

namespace tmux_cxx {
StockClientLifecycle::AttachmentPreparation::AttachmentPreparation(
    Server &server, ClientId client, bool restore, terminal::CellSize initial_size) noexcept
    : server_(server), client_(client), restore_(restore), initial_size_(initial_size) {}

StockClientLifecycle::AttachmentPreparation::~AttachmentPreparation() { (void)restore(); }

StockClientLifecycle::AttachmentPreparation::AttachmentPreparation(
    AttachmentPreparation &&other) noexcept
    : server_(other.server_), client_(other.client_),
      restore_(std::exchange(other.restore_, false)), initial_size_(other.initial_size_) {}

Result<void> StockClientLifecycle::AttachmentPreparation::restore() {
    if (!restore_)
        return {};
    auto restored = StockClientLifecycle::restore_preparation(server_, client_);
    if (restored)
        restore_ = false;
    return restored;
}

void StockClientLifecycle::AttachmentPreparation::commit() noexcept { restore_ = false; }

Result<void> StockClientLifecycle::restore_preparation(Server &server, ClientId client) {
    const auto entry = server.state_->clients.find(client);
    if (entry == server.state_->clients.end() || !entry->second->terminal)
        return {};
    return entry->second->terminal->restore();
}

Result<StockClientLifecycle::AttachmentPreparation>
StockClientLifecycle::prepare_attachment(Server &server, ClientId client) {
    const auto entry = server.state_->clients.find(client);
    if (entry == server.state_->clients.end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client no longer exists"});
    auto &state = *entry->second;
    if (!state.stock_identification_complete)
        return std::unexpected(
            TmuxError{TmuxErrorCode::unsupported, "client identification is incomplete"});
    const bool control = state.stock_compatibility &&
                         state.stock_compatibility->mode == protocol::tmux::ConnectionMode::control;
    if (!state.terminal && !control)
        return std::unexpected(TmuxError{TmuxErrorCode::unsupported,
                                         "client has no attachable terminal or control route"});
    const bool activated = state.terminal && !state.terminal->active();
    terminal::CellSize initial_size{24, 80};
    if (state.terminal) {
        auto measured = state.terminal->measure();
        if (!measured)
            return std::unexpected(measured.error());
        initial_size = *measured;
        if (auto activation = state.terminal->activate(); !activation)
            return std::unexpected(activation.error());
    }
    return AttachmentPreparation(server, client, activated, initial_size);
}

Result<void> StockClientLifecycle::resume(Server &server, ClientId client) {
    const auto entry = server.state_->clients.find(client);
    if (entry == server.state_->clients.end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client no longer exists"});
    auto &state = *entry->second;
    if (!state.stock_identification_complete || !state.session || !state.terminal)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "client is not attached to a terminal"});
    if (auto activated = state.terminal->activate(); !activated)
        return std::unexpected(activated.error());
    if (auto resized = server.resize_client(client); !resized)
        return std::unexpected(resized.error());
    SessionActivity::record(server, *state.session);
    ClientActivity::record(server, client);
    return {};
}

Result<ClientId> StockClientLifecycle::accept(Server &server) {
    if (server.state_->shutdown_attempted) {
        return std::unexpected(TmuxError{TmuxErrorCode::closed, "server is shutting down"});
    }
    auto root = server.state_->key_tables.get_or_create("root");
    if (!root)
        return std::unexpected(root.error());
    const ClientId client_id{server.state_->next_client_identity++};
    const auto revision = ++server.state_->revision;
    auto client = std::make_unique<Client>(client_id, revision);
    client->key_input.select_table(std::move(*root));
    server.state_->clients.emplace(client_id, std::move(client));
    return client_id;
}

Result<void> StockClientLifecycle::identify_terminal(
    Server &server, ClientId client_id, posix::OwnedFd input, posix::OwnedFd output,
    protocol::tmux::StockConnectionCompatibility compatibility) {
    const auto client_entry = server.state_->clients.find(client_id);
    if (client_entry == server.state_->clients.end()) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client no longer exists"});
    }
    if (client_entry->second->stock_identification_complete) {
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "client identification is already complete"});
    }
    auto client_terminal = ClientTerminal::adopt(std::move(input), std::move(output));
    if (!client_terminal) {
        return std::unexpected(client_terminal.error());
    }
    if ((*client_terminal)->size_origin() == ClientTerminalSizeOrigin::zero_dimension_defaults &&
        !protocol::tmux::activate_protocol_quirk(
            compatibility, protocol::tmux::ProtocolQuirk::zero_terminal_dimensions_use_defaults)) {
        return std::unexpected(TmuxError{TmuxErrorCode::unsupported,
                                         "connection policy rejects zero terminal dimensions"});
    }
    client_entry->second->terminal = std::move(*client_terminal);
    client_entry->second->stock_compatibility = std::move(compatibility);
    client_entry->second->stock_identification_complete = true;
    client_entry->second->revision = ++server.state_->revision;
    return {};
}

Result<void>
StockClientLifecycle::identify_command(Server &server, ClientId client_id,
                                       protocol::tmux::StockConnectionCompatibility compatibility) {
    const auto client_entry = server.state_->clients.find(client_id);
    if (client_entry == server.state_->clients.end()) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client no longer exists"});
    }
    if (client_entry->second->stock_identification_complete) {
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "client identification is already complete"});
    }
    client_entry->second->stock_compatibility = std::move(compatibility);
    client_entry->second->stock_identification_complete = true;
    client_entry->second->revision = ++server.state_->revision;
    return {};
}

Result<void> StockClientLifecycle::update_stock_compatibility(
    Server &server, ClientId client_id,
    protocol::tmux::StockConnectionCompatibility compatibility) {
    const auto client_entry = server.state_->clients.find(client_id);
    if (client_entry == server.state_->clients.end()) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client no longer exists"});
    }
    if (!client_entry->second->stock_identification_complete ||
        !client_entry->second->stock_compatibility) {
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "stock client identification is incomplete"});
    }
    client_entry->second->stock_compatibility = std::move(compatibility);
    client_entry->second->revision = ++server.state_->revision;
    return {};
}

Result<ClientSnapshot> StockClientLifecycle::depart(Server &server, ClientId client,
                                                    ClientDeparture cause) {
    const auto entry = server.state_->clients.find(client);
    if (entry == server.state_->clients.end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client no longer exists"});
    auto &state = *entry->second;
    if (!state.session)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "client is not attached to a session"});
    const auto session = server.state_->sessions.find(*state.session);
    if (session == server.state_->sessions.end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "session no longer exists"});
    if (state.terminal) {
        if (auto restored = state.terminal->restore(); !restored)
            return std::unexpected(restored.error());
    }
    state.detached_from = session->second.name;
    state.detach_requested_from.reset();
    state.departure = cause;
    state.previous_session = state.session;
    state.session.reset();
    state.status.clear_prompt();
    state.status.clear_message();
    state.key_input.clear();
    state.view.invalidate();
    state.revision = ++server.state_->revision;
    return server.state_->client_snapshot(state);
}

std::optional<ClientDeparture> StockClientLifecycle::departure(const Server &server,
                                                               ClientId client) {
    const auto entry = server.state_->clients.find(client);
    return entry == server.state_->clients.end() ? std::nullopt : entry->second->departure;
}

bool StockClientLifecycle::detach_requested(const Server &server, ClientId client) {
    const auto entry = server.state_->clients.find(client);
    return entry != server.state_->clients.end() &&
           entry->second->detach_requested_from.has_value();
}

Result<ClientSnapshot> StockClientLifecycle::complete_detach(Server &server, ClientId client) {
    const auto entry = server.state_->clients.find(client);
    if (entry == server.state_->clients.end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client no longer exists"});
    auto &state = *entry->second;
    if (!state.detach_requested_from)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "client has no detach request"});
    auto requested_from = *state.detach_requested_from;
    if (auto detached = server.detach_client(client); !detached)
        return std::unexpected(detached.error());
    state.detached_from = std::move(requested_from);
    return server.state_->client_snapshot(state);
}

void StockClientLifecycle::disconnect(Server &server, ClientId client_id) {
    const auto client_entry = server.state_->clients.find(client_id);
    if (client_entry == server.state_->clients.end()) {
        return;
    }
    server.state_->source_file_reader.cancel_client(client_id);
    server.state_->startup_configuration.disconnect(client_id);
    server.state_->clients.erase(client_entry);
    ++server.state_->revision;
}
} // namespace tmux_cxx
