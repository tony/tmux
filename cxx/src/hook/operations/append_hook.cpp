#include <tmux_cxx/hook/operations/append_hook.hpp>

#include "hook/hook_commands.hpp"
#include "hook/hook_native_codec.hpp"
#include "hook/server_hook_tables.hpp"
#include "server/api_catalogs.hpp"
#include <tmux_cxx/server/server.hpp>

namespace tmux_cxx {
Result<std::uint32_t> Server::append_hook(HookOwner owner, std::string_view name,
                                          std::string_view command_text) {
    const auto table = ServerHookTables::for_hook(*this, owner, name);
    if (!table)
        return std::unexpected(table.error());
    auto body = define_hook_commands(ServerApiCatalogs::borrow(*this).stock_commands, command_text);
    if (!body)
        return std::unexpected(body.error());
    return (*table)->append(name, std::move(*body));
}
AppendHook::Request AppendHook::read(protocol::native::NativePayloadReader &reader) {
    return {protocol::native::read_hook_owner(reader), reader.string(), reader.string()};
}

Result<AppendHook::Response> AppendHook::execute(Server &server, Request request) {
    return server.append_hook(request.owner, request.name, request.command_text);
}

protocol::native::OperationReply AppendHook::write(Response response) {
    protocol::native::NativePayloadWriter writer;
    writer.u32(response);
    return std::move(writer.bytes);
}
} // namespace tmux_cxx
