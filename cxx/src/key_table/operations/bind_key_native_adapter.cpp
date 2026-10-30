#include "connection/native_server_channel.hpp"
#include <tmux_cxx/key_table/operations/bind_key.hpp>

#include <stdexcept>

namespace tmux_cxx {
Result<void> ServerConnection::bind_key(std::string table, std::string key,
                                        std::string command_text,
                                        std::optional<std::string> note) try {
    protocol::native::NativePayloadWriter arguments;
    arguments.string(table);
    arguments.string(key);
    arguments.string(command_text);
    arguments.u16(note.has_value());
    if (note)
        arguments.string(*note);
    auto reply = invoke_operation(BindKey::description, std::move(arguments));
    if (!reply)
        return std::unexpected(reply.error());
    protocol::native::NativePayloadReader reader(*reply);
    reader.require_end();
    return {};
} catch (const std::invalid_argument &error) {
    return std::unexpected(
        channel_->operation_error(BindKey::description, TmuxErrorCode::protocol, error.what()));
} catch (const std::length_error &error) {
    return std::unexpected(channel_->operation_error(
        BindKey::description, TmuxErrorCode::invalid_argument, error.what()));
}
} // namespace tmux_cxx
