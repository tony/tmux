#include "connection/native_server_channel.hpp"
#include <tmux_cxx/key_table/operations/remove_key_table.hpp>

#include <stdexcept>

namespace tmux_cxx {
Result<bool> ServerConnection::remove_key_table(std::string table) try {
    protocol::native::NativePayloadWriter arguments;
    arguments.string(table);
    auto reply = invoke_operation(RemoveKeyTable::description, std::move(arguments));
    if (!reply)
        return std::unexpected(reply.error());
    protocol::native::NativePayloadReader reader(*reply);
    const auto value = reader.u16();
    reader.require_end();
    if (value > 1)
        throw std::invalid_argument("invalid key-table mutation result");
    return value != 0;
} catch (const std::invalid_argument &error) {
    return std::unexpected(channel_->operation_error(RemoveKeyTable::description,
                                                     TmuxErrorCode::protocol, error.what()));
} catch (const std::length_error &error) {
    return std::unexpected(channel_->operation_error(
        RemoveKeyTable::description, TmuxErrorCode::invalid_argument, error.what()));
}
} // namespace tmux_cxx
