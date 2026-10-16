#include "connection/native_server_channel.hpp"
#include "hook/hook_native_codec.hpp"
#include <tmux_cxx/hook/operations/remove_hook_member.hpp>

#include <stdexcept>

namespace tmux_cxx {
Result<bool> ServerConnection::remove_hook_member(HookOwner owner, std::string name,
                                                  std::uint32_t index) try {
    protocol::native::NativePayloadWriter arguments;
    protocol::native::write_hook_owner(arguments, owner);
    arguments.string(name);
    arguments.u32(index);
    auto reply = invoke_operation(RemoveHookMember::description, std::move(arguments));
    if (!reply)
        return std::unexpected(reply.error());
    protocol::native::NativePayloadReader reader(*reply);
    const auto value = reader.u16();
    reader.require_end();
    if (value > 1)
        throw std::invalid_argument("invalid hook mutation result");
    return value != 0;
} catch (const std::invalid_argument &error) {
    return std::unexpected(channel_->operation_error(RemoveHookMember::description,
                                                     TmuxErrorCode::protocol, error.what()));
} catch (const std::length_error &error) {
    return std::unexpected(channel_->operation_error(
        RemoveHookMember::description, TmuxErrorCode::invalid_argument, error.what()));
}
} // namespace tmux_cxx
