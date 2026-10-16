#include "connection/native_server_channel.hpp"
#include "hook/hook_native_codec.hpp"
#include <tmux_cxx/hook/operations/set_hook_member.hpp>

#include <stdexcept>

namespace tmux_cxx {
Result<void> ServerConnection::set_hook_member(HookOwner owner, std::string name,
                                               std::uint32_t index, std::string command_text) try {
    protocol::native::NativePayloadWriter arguments;
    protocol::native::write_hook_owner(arguments, owner);
    arguments.string(name);
    arguments.u32(index);
    arguments.string(command_text);
    auto reply = invoke_operation(SetHookMember::description, std::move(arguments));
    if (!reply)
        return std::unexpected(reply.error());
    protocol::native::NativePayloadReader reader(*reply);
    reader.require_end();
    return {};
} catch (const std::invalid_argument &error) {
    return std::unexpected(channel_->operation_error(SetHookMember::description,
                                                     TmuxErrorCode::protocol, error.what()));
} catch (const std::length_error &error) {
    return std::unexpected(channel_->operation_error(
        SetHookMember::description, TmuxErrorCode::invalid_argument, error.what()));
}
} // namespace tmux_cxx
