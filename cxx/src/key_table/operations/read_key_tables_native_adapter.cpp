#include "connection/native_server_channel.hpp"
#include "key_table/key_table_native_codec.hpp"
#include <tmux_cxx/key_table/operations/read_key_tables.hpp>

#include <stdexcept>

namespace tmux_cxx {
Result<KeyTablesSnapshot> ServerConnection::key_tables() try {
    protocol::native::NativePayloadWriter arguments;

    auto reply = invoke_operation(ReadKeyTables::description, std::move(arguments));
    if (!reply)
        return std::unexpected(reply.error());
    protocol::native::NativePayloadReader reader(*reply);
    auto snapshot = protocol::native::read_key_tables_snapshot(reader);
    reader.require_end();
    if (snapshot.server_instance != channel_->observed_server_instance())
        throw std::invalid_argument("key-table inspection returned a different owner");
    return snapshot;
} catch (const std::invalid_argument &error) {
    return std::unexpected(channel_->operation_error(ReadKeyTables::description,
                                                     TmuxErrorCode::protocol, error.what()));
} catch (const std::length_error &error) {
    return std::unexpected(channel_->operation_error(
        ReadKeyTables::description, TmuxErrorCode::invalid_argument, error.what()));
}
} // namespace tmux_cxx
