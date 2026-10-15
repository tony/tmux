#include "pane/pane_target.hpp"

#include "commands/command.hpp"

#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <algorithm>
#include <charconv>
#include <vector>

namespace tmux_cxx {
std::optional<PaneId> parse_pane_target(std::string_view target) {
    if (target.size() < 2 || target.front() != '%') {
        return std::nullopt;
    }
    std::uint64_t value = 0;
    const auto [end, error] =
        std::from_chars(target.data() + 1, target.data() + target.size(), value);
    if (error != std::errc{} || end != target.data() + target.size() || value == 0) {
        return std::nullopt;
    }
    return PaneId{value};
}

Result<ResolvedPaneTarget> resolve_pane_target(commands::CommandInvocation &invocation,
                                               PaneId pane) {
    const auto clients = ListClients::execute(invocation.server, {});
    if (!clients)
        return std::unexpected(clients.error());
    std::optional<SessionId> attached;
    if (invocation.context.client) {
        const auto client =
            std::ranges::find(*clients, *invocation.context.client, &ClientSnapshot::id);
        if (client == clients->end())
            return std::unexpected(
                TmuxError{TmuxErrorCode::not_found, "invoking client no longer exists"});
        attached = client->session;
    }
    const auto sessions = ListSessions::execute(invocation.server, {});
    if (!sessions)
        return std::unexpected(sessions.error());
    std::vector<WindowLinkSnapshot> memberships;
    std::optional<PaneSnapshot> observed;
    for (const auto &session : *sessions) {
        const auto links = ListWindowLinks::execute(invocation.server, {session.id});
        if (!links)
            return std::unexpected(links.error());
        for (const auto &link : *links) {
            if (!observed && std::ranges::find(memberships, link.window,
                                               &WindowLinkSnapshot::window) == memberships.end()) {
                const auto panes = ListPanes::execute(invocation.server, {link.window});
                if (!panes)
                    return std::unexpected(panes.error());
                const auto found = std::ranges::find(*panes, pane, &PaneSnapshot::id);
                if (found != panes->end())
                    observed = *found;
            }
            memberships.push_back(link);
        }
    }
    if (!observed)
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "pane no longer exists"});
    const WindowLinkSnapshot *chosen = nullptr;
    bool ambiguous = false;
    for (const auto &session : *sessions) {
        const WindowLinkSnapshot *candidate = nullptr;
        for (const auto &link : memberships) {
            if (link.session != session.id || link.window != observed->window)
                continue;
            if (candidate == nullptr)
                candidate = &link;
            if (link.id == session.link) {
                candidate = &link;
                break;
            }
        }
        if (candidate == nullptr)
            continue;
        if (attached == session.id)
            return ResolvedPaneTarget{*observed,
                                      commands::CommandTarget{candidate->session, candidate->id,
                                                              observed->window, observed->id}};
        if (chosen != nullptr)
            ambiguous = true;
        else
            chosen = candidate;
    }
    if (ambiguous || chosen == nullptr)
        return ResolvedPaneTarget{*observed, std::nullopt};
    return ResolvedPaneTarget{*observed, commands::CommandTarget{chosen->session, chosen->id,
                                                                 observed->window, observed->id}};
}
} // namespace tmux_cxx
