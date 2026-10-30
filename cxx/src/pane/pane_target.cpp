#include "pane/pane_target.hpp"

#include "commands/command.hpp"
#include "session/session_selection.hpp"

#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/session/operations/read_session_window_selection.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <algorithm>
#include <charconv>
#include <iterator>
#include <limits>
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

/** @brief Resolve the command's window before choosing its retained pane or an active-pane offset.
 */
Result<ResolvedPaneTarget> resolve_context_pane_target(commands::CommandInvocation &invocation,
                                                       std::optional<PaneOffset> offset) {
    auto current = commands::resolve_default_command_target(invocation.server, invocation.context);
    if (!current)
        return std::unexpected(current.error());
    const auto panes = ListPanes::execute(invocation.server, {current->window});
    if (!panes)
        return std::unexpected(panes.error());
    if (offset) {
        if (offset->steps == 0 || offset->steps == std::numeric_limits<std::int32_t>::min())
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                             "pane offset requires 1..2147483647 steps"});
        const auto active = std::ranges::find(*panes, true, &PaneSnapshot::active);
        if (active == panes->end())
            return std::unexpected(
                TmuxError{TmuxErrorCode::not_found, "selected window has no active pane"});
        const auto count = static_cast<std::int64_t>(panes->size());
        const auto index =
            (std::distance(panes->begin(), active) + offset->steps % count + count) % count;
        const auto &pane = (*panes)[static_cast<std::size_t>(index)];
        current->pane = pane.id;
        return ResolvedPaneTarget{pane, *current};
    }
    const auto pane = std::ranges::find(*panes, current->pane, &PaneSnapshot::id);
    if (pane == panes->end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "pane no longer exists"});
    return ResolvedPaneTarget{*pane, *current};
}
} // namespace

std::optional<PaneId> parse_pane_id(std::string_view target) {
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

std::optional<PaneTarget> parse_pane_target(std::string_view target) {
    if (const auto pane = parse_pane_id(target))
        return PaneTarget{*pane};
    if (target.size() < 3 || !target.starts_with(":.") || (target[2] != '+' && target[2] != '-'))
        return std::nullopt;
    std::int32_t steps = 1;
    if (target.size() > 3) {
        const auto [end, error] =
            std::from_chars(target.data() + 3, target.data() + target.size(), steps);
        if (error != std::errc{} || end != target.data() + target.size() || steps <= 0)
            return std::nullopt;
    }
    return PaneTarget{PaneOffset{target[2] == '+' ? steps : -steps}};
}

Result<ResolvedPaneTarget> resolve_pane_target(commands::CommandInvocation &invocation,
                                               const std::optional<PaneTarget> &target) {
    if (!target)
        return resolve_context_pane_target(invocation, std::nullopt);
    if (const auto *offset = std::get_if<PaneOffset>(&*target))
        return resolve_context_pane_target(invocation, *offset);
    const auto pane = std::get<PaneId>(*target);
    const auto attached =
        commands::invoking_client_session(invocation.server, invocation.context.client);
    if (!attached)
        return std::unexpected(attached.error());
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
    const auto *chosen =
        pane_window_membership(observed->window, *attached, *sessions, memberships);
    if (chosen == nullptr)
        return ResolvedPaneTarget{*observed, std::nullopt};
    return ResolvedPaneTarget{*observed, commands::CommandTarget{chosen->session, chosen->id,
                                                                 observed->window, observed->id}};
}
Result<commands::CommandTarget>
resolve_pane_command_target(commands::CommandInvocation &invocation,
                            const std::optional<PaneTarget> &requested) {
    const auto target = resolve_pane_target(invocation, requested);
    if (!target)
        return std::unexpected(target.error());
    if (!requested || std::holds_alternative<PaneOffset>(*requested))
        return *target->current;
    const auto session = SessionSelection::most_recent(invocation.server, target->pane.window);
    if (!session)
        return std::unexpected(session.error());
    const auto links = ListWindowLinks::execute(invocation.server, {*session});
    if (!links)
        return std::unexpected(links.error());
    const auto selected = ReadSessionWindowSelection::execute(invocation.server, {*session});
    if (!selected)
        return std::unexpected(selected.error());
    const WindowLinkSnapshot *membership = nullptr;
    for (const auto &link : *links) {
        if (link.window != target->pane.window)
            continue;
        if (!membership || link.index < membership->index)
            membership = &link;
        if (link.id == selected->current_link) {
            membership = &link;
            break;
        }
    }
    if (!membership)
        return std::unexpected(
            TmuxError{TmuxErrorCode::not_found, "pane has no session membership"});
    return commands::CommandTarget{*session, membership->id, target->pane.window, target->pane.id};
}
} // namespace tmux_cxx
