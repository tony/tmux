#include <tmux_cxx/hook/operations/remove_hook_member.hpp>

#include "hook/hook_native_codec.hpp"
#include "hook/server_hook_tables.hpp"
#include <tmux_cxx/server/server.hpp>

namespace tmux_cxx {
Result<bool> Server::remove_hook_member(HookOwner owner, std::string_view name,
                                        std::uint32_t index) {
    const auto table = ServerHookTables::for_hook(*this, owner, name);
    if (!table)
        return std::unexpected(table.error());
    return (*table)->remove_member(name, index);
}
RemoveHookMember::Request RemoveHookMember::read(protocol::native::NativePayloadReader &reader) {
    return {protocol::native::read_hook_owner(reader), reader.string(), reader.u32()};
}

Result<RemoveHookMember::Response> RemoveHookMember::execute(Server &server, Request request) {
    return server.remove_hook_member(request.owner, request.name, request.index);
}

protocol::native::OperationReply RemoveHookMember::write(Response response) {
    protocol::native::NativePayloadWriter writer;
    writer.u16(response);
    return std::move(writer.bytes);
}
} // namespace tmux_cxx
