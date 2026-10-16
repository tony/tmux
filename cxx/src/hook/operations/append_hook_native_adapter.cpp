#include "connection/native_server_channel.hpp"
#include "hook/hook_limits.hpp"
#include "hook/hook_native_codec.hpp"
#include <tmux_cxx/hook/operations/append_hook.hpp>

#include <stdexcept>

namespace tmux_cxx {
Result<std::uint32_t> ServerConnection::append_hook(HookOwner owner, std::string name,
                                                    std::string command_text) try {
    protocol::native::NativePayloadWriter arguments;
    protocol::native::write_hook_owner(arguments, owner);
    arguments.string(name);
    arguments.string(command_text);
    auto reply = invoke_operation(AppendHook::description, std::move(arguments));
    if (!reply)
        return std::unexpected(reply.error());
    protocol::native::NativePayloadReader reader(*reply);
    const auto value = reader.u32();
    reader.require_end();
    if (value >= hook_table_member_limit)
        throw std::invalid_argument("appended hook index exceeds the member bound");
    return value;
} catch (const std::invalid_argument &error) {
    return std::unexpected(
        channel_->operation_error(AppendHook::description, TmuxErrorCode::protocol, error.what()));
} catch (const std::length_error &error) {
    return std::unexpected(channel_->operation_error(
        AppendHook::description, TmuxErrorCode::invalid_argument, error.what()));
}
} // namespace tmux_cxx
