#include "client/operations/detach_client_command.hpp"

#include "client/attached_client_selection.hpp"
#include "commands/session_target.hpp"

namespace tmux_cxx {
Result<DetachClientCommand::Request>
DetachClientCommand::read(const commands::CommandArguments &arguments) {
    Request request{std::nullopt, arguments.flag('a') != nullptr};
    if (const auto session = arguments.value('s')) {
        if (session->empty())
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "detach session target is empty"});
        request.session = *session;
    }
    return request;
}

Result<commands::CommandOutcome>
DetachClientCommand::execute(commands::CommandInvocation &invocation, Request request) {
    const auto target = AttachedClientSelection::resolve(invocation.server, invocation.context);
    if (!target)
        return std::unexpected(target.error());
    if (!request.session && !request.other_clients) {
        const auto detached = RequestClientDetach::execute(invocation.server, {*target});
        if (!detached)
            return std::unexpected(detached.error());
        return commands::CommandOutcome{};
    }
    std::optional<SessionId> session;
    if (request.session) {
        const auto resolved = commands::resolve_session_target(invocation.server, *request.session);
        if (!resolved) {
            if (resolved.error().code == TmuxErrorCode::not_found)
                return commands::CommandOutcome{};
            return std::unexpected(resolved.error());
        }
        session = *resolved;
    }
    const auto clients = ListClients::execute(invocation.server, {});
    if (!clients)
        return std::unexpected(clients.error());
    for (const auto &client : *clients) {
        if (!client.session || (session ? client.session != session : client.id == *target))
            continue;
        const auto detached = RequestClientDetach::execute(invocation.server, {client.id});
        if (!detached)
            return std::unexpected(detached.error());
    }
    return commands::CommandOutcome{};
}
} // namespace tmux_cxx
