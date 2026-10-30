#include <tmux_cxx/client/operations/select_client_key_table.hpp>

#include "client/client.hpp"
#include "protocol/native/framing.hpp"
#include "server/state.hpp"
#include <tmux_cxx/server/server.hpp>

namespace tmux_cxx {
Result<void> Server::select_client_key_table(ClientId client, std::string_view table) {
    const auto entry = state_->clients.find(client);
    if (entry == state_->clients.end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client not found"});
    auto &selected_client = *entry->second;
    if (!selected_client.stock_identification_complete || !selected_client.session ||
        !state_->sessions.contains(*selected_client.session) || selected_client.departure)
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client is not attached"});
    auto selected_table = state_->key_tables.find(table);
    if (!selected_table)
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "key table not found"});
    selected_client.key_input.select_table(std::move(selected_table));
    return {};
}

SelectClientKeyTable::Request
SelectClientKeyTable::read(protocol::native::NativePayloadReader &reader) {
    return {ClientId{reader.u64()}, reader.string()};
}

Result<SelectClientKeyTable::Response> SelectClientKeyTable::execute(Server &server,
                                                                     Request request) {
    return server.select_client_key_table(request.client, request.table);
}

protocol::native::OperationReply SelectClientKeyTable::write() { return protocol::native::Bytes{}; }
} // namespace tmux_cxx
