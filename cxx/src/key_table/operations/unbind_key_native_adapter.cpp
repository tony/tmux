#include "connection/native_server_channel.hpp"
#include <tmux_cxx/key_table/operations/unbind_key.hpp>

#include <stdexcept>

namespace tmux_cxx {
Result<bool> ServerConnection::unbind_key(std::string table, std::string key) try {
    protocol::native::NativePayloadWriter arguments;
    arguments.string(table);
    arguments.string(key);
    auto reply = invoke_operation(UnbindKey::description, std::move(arguments));
    if (!reply)
        return std::unexpected(reply.error());
    protocol::native::NativePayloadReader reader(*reply);
    const auto value = reader.u16();
    reader.require_end();
    if (value > 1)
        throw std::invalid_argument("invalid key-table mutation result");
    return value != 0;
} catch (const std::invalid_argument &error) {
    return std::unexpected(
        channel_->operation_error(UnbindKey::description, TmuxErrorCode::protocol, error.what()));
} catch (const std::length_error &error) {
    return std::unexpected(channel_->operation_error(
        UnbindKey::description, TmuxErrorCode::invalid_argument, error.what()));
}
} // namespace tmux_cxx
