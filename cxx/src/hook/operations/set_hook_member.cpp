#include <tmux_cxx/hook/operations/set_hook_member.hpp>

#include "hook/hook_commands.hpp"
#include "hook/hook_native_codec.hpp"
#include "hook/server_hook_tables.hpp"
#include "server/api_catalogs.hpp"
#include <tmux_cxx/server/server.hpp>

namespace tmux_cxx {
Result<void> Server::set_hook_member(HookOwner owner, std::string_view name, std::uint32_t index,
                                     std::string_view command_text) {
    const auto table = ServerHookTables::for_hook(*this, owner, name);
    if (!table)
        return std::unexpected(table.error());
    auto body = define_hook_commands(ServerApiCatalogs::borrow(*this).stock_commands, command_text);
    if (!body)
        return std::unexpected(body.error());
    return (*table)->set_member(name, index, std::move(*body));
}
SetHookMember::Request SetHookMember::read(protocol::native::NativePayloadReader &reader) {
    return {protocol::native::read_hook_owner(reader), reader.string(), reader.u32(),
            reader.string()};
}

Result<SetHookMember::Response> SetHookMember::execute(Server &server, Request request) {
    return server.set_hook_member(request.owner, request.name, request.index, request.command_text);
}

protocol::native::OperationReply SetHookMember::write() { return protocol::native::Bytes{}; }
} // namespace tmux_cxx
