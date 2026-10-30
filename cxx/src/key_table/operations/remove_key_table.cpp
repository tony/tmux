#include <tmux_cxx/key_table/operations/remove_key_table.hpp>

#include "client/client.hpp"
#include "protocol/native/framing.hpp"
#include "server/state.hpp"
#include <tmux_cxx/server/server.hpp>

namespace tmux_cxx {
Result<bool> Server::remove_key_table(std::string_view table) {
    const auto selected = state_->key_tables.find(table);
    bool needs_reset = false;
    if (selected) {
        for (const auto &[identity, client] : state_->clients) {
            if (client->key_input.selected_table() == selected.get()) {
                needs_reset = true;
                break;
            }
        }
    }
    auto removal = state_->key_tables.remove(table, needs_reset);
    if (!removal)
        return std::unexpected(removal.error());
    if (!removal->removed)
        return false;
    if (needs_reset) {
        for (const auto &[identity, client] : state_->clients) {
            if (client->key_input.selected_table() == removal->removed.get())
                client->key_input.select_table(removal->root);
        }
    }
    return true;
}

RemoveKeyTable::Request RemoveKeyTable::read(protocol::native::NativePayloadReader &reader) {
    return {reader.string()};
}

Result<RemoveKeyTable::Response> RemoveKeyTable::execute(Server &server, Request request) {
    return server.remove_key_table(request.table);
}

protocol::native::OperationReply RemoveKeyTable::write(Response response) {
    protocol::native::NativePayloadWriter writer;
    writer.u16(response);
    return std::move(writer.bytes);
}
} // namespace tmux_cxx
