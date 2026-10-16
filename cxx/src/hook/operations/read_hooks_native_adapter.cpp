#include "connection/native_server_channel.hpp"
#include "hook/hook_native_codec.hpp"
#include <tmux_cxx/hook/operations/read_hooks.hpp>

#include <stdexcept>

namespace tmux_cxx {
Result<HookTableSnapshot> ServerConnection::hooks(HookOwner owner) try {
    protocol::native::NativePayloadWriter arguments;
    protocol::native::write_hook_owner(arguments, owner);
    auto reply = invoke_operation(ReadHooks::description, std::move(arguments));
    if (!reply)
        return std::unexpected(reply.error());
    protocol::native::NativePayloadReader reader(*reply);
    auto snapshot = protocol::native::read_hook_table_snapshot(reader);
    reader.require_end();
    if (snapshot.server_instance != channel_->observed_server_instance() || snapshot.owner != owner)
        throw std::invalid_argument("hook inspection returned a different owner");
    return snapshot;
} catch (const std::invalid_argument &error) {
    return std::unexpected(
        channel_->operation_error(ReadHooks::description, TmuxErrorCode::protocol, error.what()));
} catch (const std::length_error &error) {
    return std::unexpected(channel_->operation_error(
        ReadHooks::description, TmuxErrorCode::invalid_argument, error.what()));
}
} // namespace tmux_cxx
