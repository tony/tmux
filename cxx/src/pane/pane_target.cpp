#include "pane/pane_target.hpp"

#include "commands/command.hpp"
#include "session/session_selection.hpp"

#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <algorithm>
#include <charconv>
#include <span>
#include <vector>

namespace tmux_cxx {
namespace {
/** @brief Borrow the pane's membership in the attached session, or in its sole containing session.
 * @details Null means no unambiguous membership; the result borrows from memberships. */
const WindowLinkSnapshot *pane_window_membership(WindowId window, std::optional<SessionId> attached,
                                                 std::span<const SessionSnapshot> sessions,
                                                 std::span<const WindowLinkSnapshot> memberships) {
    const WindowLinkSnapshot *chosen = nullptr;
    bool ambiguous = false;
    for (const auto &session : sessions) {
        const WindowLinkSnapshot *candidate = nullptr;
        for (const auto &link : memberships) {
            if (link.session != session.id || link.window != window)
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
            return candidate;
        if (chosen != nullptr)
            ambiguous = true;
        else
            chosen = candidate;
    }
    return ambiguous ? nullptr : chosen;
}

/** @brief Preserve a live queued membership or observe the selected pane of the fallback session.
 * @details The invoking client must already be validated; this lookup changes no selection. */
Result<ResolvedPaneTarget> resolve_default_pane_target(commands::CommandInvocation &invocation,
                                                       std::optional<SessionId> attached) {
    auto current = invocation.context.current;
    if (current) {
        const auto valid = commands::command_target_is_live(invocation.server, *current);
        if (!valid)
            return std::unexpected(valid.error());
        if (!*valid)
            current.reset();
    }
    if (!current) {
        const auto session = attached ? Result<SessionId>{*attached}
                                      : SessionSelection::most_recent(invocation.server);
        if (!session)
            return std::unexpected(session.error());
        const auto sessions = ListSessions::execute(invocation.server, {});
        if (!sessions)
            return std::unexpected(sessions.error());
        const auto selected = std::ranges::find(*sessions, *session, &SessionSnapshot::id);
        if (selected == sessions->end())
            return std::unexpected(TmuxError{TmuxErrorCode::not_found, "session no longer exists"});
        current =
            commands::CommandTarget{selected->id, selected->link, selected->window, selected->pane};
    }
    const auto panes = ListPanes::execute(invocation.server, {current->window});
    if (!panes)
        return std::unexpected(panes.error());
    const auto pane = std::ranges::find(*panes, current->pane, &PaneSnapshot::id);
    if (pane == panes->end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "pane no longer exists"});
    return ResolvedPaneTarget{*pane, current};
}
} // namespace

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
                                               std::optional<PaneId> pane) {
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
    if (!pane)
        return resolve_default_pane_target(invocation, attached);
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
                const auto found = std::ranges::find(*panes, *pane, &PaneSnapshot::id);
                if (found != panes->end())
                    observed = *found;
            }
            memberships.push_back(link);
        }
    }
    if (!observed)
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "pane no longer exists"});
    const auto *chosen = pane_window_membership(observed->window, attached, *sessions, memberships);
    if (chosen == nullptr)
        return ResolvedPaneTarget{*observed, std::nullopt};
    return ResolvedPaneTarget{*observed, commands::CommandTarget{chosen->session, chosen->id,
                                                                 observed->window, observed->id}};
}
} // namespace tmux_cxx
