#include "connection/native_server_channel.hpp"
#include <tmux_cxx/client/operations/select_client_key_table.hpp>

#include <stdexcept>

namespace tmux_cxx {
Result<void> ServerConnection::select_client_key_table(ClientId client, std::string table) try {
    protocol::native::NativePayloadWriter arguments;
    arguments.u64(client.value);
    arguments.string(table);
    auto reply = invoke_operation(SelectClientKeyTable::description, std::move(arguments));
    if (!reply)
        return std::unexpected(reply.error());
    protocol::native::NativePayloadReader reader(*reply);
    reader.require_end();
    return {};
} catch (const std::invalid_argument &error) {
    return std::unexpected(channel_->operation_error(SelectClientKeyTable::description,
                                                     TmuxErrorCode::protocol, error.what()));
} catch (const std::length_error &error) {
    return std::unexpected(channel_->operation_error(
        SelectClientKeyTable::description, TmuxErrorCode::invalid_argument, error.what()));
}
} // namespace tmux_cxx
