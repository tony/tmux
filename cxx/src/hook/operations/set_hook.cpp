#include <tmux_cxx/hook/operations/set_hook.hpp>

#include "hook/hook_commands.hpp"
#include "hook/hook_native_codec.hpp"
#include "hook/server_hook_tables.hpp"
#include "server/api_catalogs.hpp"
#include <tmux_cxx/server/server.hpp>

#include <stdexcept>

namespace tmux_cxx {
Result<void> Server::set_hook(HookOwner owner, std::string_view name,
                              std::optional<std::string_view> command_text) {
    const auto table = ServerHookTables::for_hook(*this, owner, name);
    if (!table)
        return std::unexpected(table.error());
    std::optional<commands::CommandList> body;
    if (command_text) {
        auto parsed =
            define_hook_commands(ServerApiCatalogs::borrow(*this).stock_commands, *command_text);
        if (!parsed)
            return std::unexpected(parsed.error());
        body = std::move(*parsed);
    }
    return (*table)->replace(name, std::move(body));
}
SetHook::Request SetHook::read(protocol::native::NativePayloadReader &reader) {
    auto owner = protocol::native::read_hook_owner(reader);
    auto name = reader.string();
    const auto present = reader.u16();
    if (present > 1)
        throw std::invalid_argument("invalid hook command presence");
    return {owner, std::move(name), present ? std::optional{reader.string()} : std::nullopt};
}

Result<SetHook::Response> SetHook::execute(Server &server, Request request) {
    return server.set_hook(request.owner, request.name,
                           request.command_text
                               ? std::optional<std::string_view>{*request.command_text}
                               : std::nullopt);
}

protocol::native::OperationReply SetHook::write() { return protocol::native::Bytes{}; }
} // namespace tmux_cxx
