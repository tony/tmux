#include <tmux_cxx/hook/operations/unset_hook.hpp>

#include "hook/hook_native_codec.hpp"
#include "hook/server_hook_tables.hpp"
#include <tmux_cxx/server/server.hpp>

namespace tmux_cxx {
Result<bool> Server::unset_hook(HookOwner owner, std::string_view name) {
    const auto table = ServerHookTables::for_hook(*this, owner, name);
    if (!table)
        return std::unexpected(table.error());
    return (*table)->unset(name);
}
UnsetHook::Request UnsetHook::read(protocol::native::NativePayloadReader &reader) {
    return {protocol::native::read_hook_owner(reader), reader.string()};
}

Result<UnsetHook::Response> UnsetHook::execute(Server &server, Request request) {
    return server.unset_hook(request.owner, request.name);
}

protocol::native::OperationReply UnsetHook::write(Response response) {
    protocol::native::NativePayloadWriter writer;
    writer.u16(response);
    return std::move(writer.bytes);
}
} // namespace tmux_cxx
