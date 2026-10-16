#include <tmux_cxx/hook/operations/read_hooks.hpp>

#include "hook/hook_native_codec.hpp"
#include "hook/server_hook_tables.hpp"
#include "server/api_catalogs.hpp"
#include <tmux_cxx/server/server.hpp>

namespace tmux_cxx {
Result<HookTableSnapshot> Server::hooks(HookOwner owner) const {
    const auto table = ServerHookTables::for_owner(*this, owner);
    if (!table)
        return std::unexpected(table.error());
    HookTableSnapshot snapshot{server_instance(), owner, {}};
    for (const auto &description : ServerApiCatalogs::borrow(*this).hooks.descriptions()) {
        if (!ServerHookTables::accepts(owner, description.scope))
            continue;
        HookSnapshot hook{std::string(description.name), description.scope, std::nullopt};
        if (const auto *members = (*table)->local(description.name)) {
            hook.members.emplace();
            hook.members->reserve(members->size());
            for (const auto &[index, body] : *members) {
                HookMemberSnapshot member{index, {}};
                member.commands.reserve(body.size());
                for (const auto &entry : body.entries()) {
                    const auto arguments = entry.definition.arguments();
                    member.commands.push_back({std::string(entry.definition.name()),
                                               {arguments.begin(), arguments.end()}});
                }
                hook.members->push_back(std::move(member));
            }
        }
        snapshot.hooks.push_back(std::move(hook));
    }
    return snapshot;
}
ReadHooks::Request ReadHooks::read(protocol::native::NativePayloadReader &reader) {
    return {protocol::native::read_hook_owner(reader)};
}

Result<ReadHooks::Response> ReadHooks::execute(Server &server, Request request) {
    return server.hooks(request.owner);
}

protocol::native::OperationReply ReadHooks::write(Response response) {
    protocol::native::NativePayloadWriter writer;
    protocol::native::write_hook_table_snapshot(writer, response);
    return std::move(writer.bytes);
}
} // namespace tmux_cxx
