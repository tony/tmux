#include "commands/command_context.hpp"
#include "client/attached_client_selection.hpp"
#include "session/session_selection.hpp"

#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/server/server.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>

#include <algorithm>

namespace tmux_cxx::commands {
Result<bool> command_target_is_live(const Server &server, const CommandTarget &target) {
    const auto memberships = server.window_links(target.session);
    if (!memberships) {
        if (memberships.error().code == TmuxErrorCode::not_found)
            return false;
        return std::unexpected(memberships.error());
    }
    const auto membership =
        std::ranges::find(*memberships, target.window_link, &WindowLinkSnapshot::id);
    if (membership == memberships->end() || membership->session != target.session ||
        membership->window != target.window)
        return false;
    const auto panes = server.panes(target.window);
    if (!panes) {
        if (panes.error().code == TmuxErrorCode::not_found)
            return false;
        return std::unexpected(panes.error());
    }
    return std::ranges::find(*panes, target.pane, &PaneSnapshot::id) != panes->end();
}

Result<std::optional<SessionId>> invoking_client_session(Server &server,
                                                         std::optional<ClientId> client) {
    if (!client)
        return std::optional<SessionId>{};
    const auto clients = ListClients::execute(server, {});
    if (!clients)
        return std::unexpected(clients.error());
    const auto found = std::ranges::find(*clients, *client, &ClientSnapshot::id);
    if (found == clients->end())
        return std::unexpected(
            TmuxError{TmuxErrorCode::not_found, "invoking client no longer exists"});
    return found->session;
}

Result<CommandTarget> resolve_default_command_target(Server &server,
                                                     const CommandContext &context) {
    const auto attached = invoking_client_session(server, context.client);
    if (!attached)
        return std::unexpected(attached.error());
    if (context.current) {
        const auto valid = command_target_is_live(server, *context.current);
        if (!valid)
            return std::unexpected(valid.error());
        if (*valid)
            return *context.current;
    }
    const auto session =
        *attached ? Result<SessionId>{**attached} : SessionSelection::most_recent(server);
    if (!session)
        return std::unexpected(session.error());
    const auto sessions = ListSessions::execute(server, {});
    if (!sessions)
        return std::unexpected(sessions.error());
    const auto selected = std::ranges::find(*sessions, *session, &SessionSnapshot::id);
    if (selected == sessions->end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "session no longer exists"});
    return CommandTarget{selected->id, selected->link, selected->window, selected->pane};
}

Result<CommandTarget> resolve_client_command_target(Server &server, const CommandContext &context) {
    const auto client = AttachedClientSelection::resolve(server, context);
    return resolve_default_command_target(
        server, {.client = client ? std::optional{*client} : context.client});
}
} // namespace tmux_cxx::commands
