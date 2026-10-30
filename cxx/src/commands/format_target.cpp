#include "commands/format_target.hpp"

#include "pane/pane_target.hpp"
#include "session/session_selection.hpp"

#include <algorithm>
#include <charconv>
#include <limits>

namespace tmux_cxx::commands {
namespace {
/** @brief Parse one complete positive tmux identity without accepting partial or overflowed input.
 */
Result<std::uint64_t> target_identity(std::string_view text) {
    std::uint64_t identity = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), identity);
    if (error != std::errc{} || end != text.data() + text.size() || identity == 0) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "invalid tmux target identity"});
    }
    return identity;
}
/** @brief Parse a complete nonnegative membership or pane index within tmux's signed index bound.
 */
Result<std::uint32_t> target_index(std::string_view text) {
    std::uint32_t index = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), index);
    if (error != std::errc{} || end != text.data() + text.size() ||
        index > static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "target index requires 0..2147483647"});
    }
    return index;
}
/** @brief Choose the current matching membership, then the first index, within one session. */
const WindowLinkSnapshot *window_membership(const FormatSessionTarget &session, WindowId window) {
    const auto current = std::ranges::find(session.links, session.current, &WindowLinkSnapshot::id);
    if (current != session.links.end() && current->window == window) {
        return &*current;
    }
    const auto found = std::ranges::find(session.links, window, &WindowLinkSnapshot::window);
    return found == session.links.end() ? nullptr : &*found;
}
/** @brief Resolve an identity through the attached session or its sole owning session context. */
Result<FormatWindowTarget> resolve_window_identity(const FormatTargets &targets, WindowId window) {
    if (targets.attached) {
        const auto attached = std::ranges::find_if(
            targets.sessions,
            /** @brief Locate the invoking client's captured session context. */
            [&targets](const auto &session) {
                return session.values.session.id == *targets.attached;
            });
        if (attached != targets.sessions.end()) {
            if (const auto *link = window_membership(*attached, window)) {
                return capture_format_window(targets, *attached, *link);
            }
        }
    }
    const FormatSessionTarget *owner = nullptr;
    const WindowLinkSnapshot *membership = nullptr;
    for (const auto &session : targets.sessions) {
        if (const auto *link = window_membership(session, window)) {
            if (owner != nullptr) {
                return std::unexpected(
                    TmuxError{TmuxErrorCode::invalid_argument,
                              "linked window target is ambiguous; use session:index"});
            }
            owner = &session;
            membership = link;
        }
    }
    if (owner == nullptr) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "window no longer exists"});
    }
    return capture_format_window(targets, *owner, *membership);
}
} // namespace

CommandTarget FormatWindowTarget::command_target() const {
    return {context.session->session.id, context.window_link->link.id, context.window->window.id,
            context.pane->pane.id};
}

Result<FormatTargets> capture_format_targets(CommandInvocation &invocation) {
    auto sessions = ListSessions::execute(invocation.server, {});
    if (!sessions) {
        return std::unexpected(sessions.error());
    }
    auto clients = ListClients::execute(invocation.server, {});
    if (!clients) {
        return std::unexpected(clients.error());
    }
    std::ranges::sort(*sessions, {}, &SessionSnapshot::name);
    FormatTargets captured{.server = invocation.server,
                           .sessions = {},
                           .attached = std::nullopt,
                           .current = std::nullopt,
                           .hook = invocation.context.hook};
    if (invocation.context.client) {
        const auto client =
            std::ranges::find(*clients, *invocation.context.client, &ClientSnapshot::id);
        if (client == clients->end())
            return std::unexpected(
                TmuxError{TmuxErrorCode::not_found, "invoking client no longer exists"});
        captured.attached = client->session;
    }
    captured.sessions.reserve(sessions->size());
    for (auto &session : *sessions) {
        auto links = ListWindowLinks::execute(invocation.server, {session.id});
        if (!links) {
            return std::unexpected(links.error());
        }
        auto selection = ReadSessionWindowSelection::execute(invocation.server, {session.id});
        if (!selection) {
            return std::unexpected(selection.error());
        }
        std::ranges::sort(*links, {}, &WindowLinkSnapshot::index);
        const auto attached =
            std::ranges::count(*clients, std::optional{session.id}, &ClientSnapshot::session);
        SessionFormatValues values{std::move(session), links->size(),
                                   static_cast<std::uint64_t>(attached)};
        captured.sessions.push_back({std::move(values), std::move(*links), selection->current_link,
                                     selection->previous_link});
    }
    if (invocation.context.current) {
        const auto valid = command_target_is_live(invocation.server, *invocation.context.current);
        if (!valid)
            return std::unexpected(valid.error());
        if (*valid)
            captured.current = invocation.context.current;
    }
    if (!captured.current && !captured.attached && !captured.sessions.empty()) {
        const auto recent = SessionSelection::most_recent(invocation.server);
        if (!recent)
            return std::unexpected(recent.error());
        for (const auto &entry : captured.sessions) {
            const auto &session = entry.values.session;
            if (session.id == *recent) {
                captured.current =
                    CommandTarget{session.id, session.link, session.window, session.pane};
                break;
            }
        }
    }
    return captured;
}

Result<const FormatSessionTarget *> resolve_format_session(const FormatTargets &targets,
                                                           std::optional<std::string_view> target) {
    if (target && (target->find(':') != target->npos || target->starts_with('@') ||
                   target->starts_with('%'))) {
        auto resolved = resolve_format_target(targets, target);
        if (!resolved)
            return std::unexpected(resolved.error());
        for (const auto &session : targets.sessions) {
            if (session.values.session.id == resolved->context.session->session.id) {
                return &session;
            }
        }
        return std::unexpected(
            TmuxError{TmuxErrorCode::not_found, "target session no longer exists"});
    }
    if (!target) {
        if (targets.current) {
            for (const auto &session : targets.sessions) {
                if (session.values.session.id == targets.current->session)
                    return &session;
            }
        }
        if (targets.attached) {
            for (const auto &session : targets.sessions) {
                if (session.values.session.id == *targets.attached) {
                    return &session;
                }
            }
        }
        if (targets.sessions.size() == 1) {
            return &targets.sessions.front();
        }
        if (targets.sessions.empty()) {
            return std::unexpected(TmuxError{TmuxErrorCode::not_found, "no current session"});
        }
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument,
                      "current session is ambiguous; use an explicit -t target"});
    }
    std::optional<SessionId> identity;
    if (target->starts_with('$')) {
        auto parsed = target_identity(target->substr(1));
        if (!parsed) {
            return std::unexpected(parsed.error());
        }
        identity = SessionId{*parsed};
    }
    for (const auto &session : targets.sessions) {
        if ((identity && session.values.session.id == *identity) ||
            (!identity && session.values.session.name == *target)) {
            return &session;
        }
    }
    return std::unexpected(TmuxError{TmuxErrorCode::not_found, "session no longer exists"});
}

Result<void> select_format_pane(const FormatTargets &targets, FormatWindowTarget &window,
                                PaneId pane) {
    const auto found = std::ranges::find(window.panes, pane, &PaneSnapshot::id);
    if (found == window.panes.end()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::not_found, "pane no longer exists in this window"});
    }
    auto status = ReadPaneStatus::execute(targets.server, {pane});
    if (!status) {
        return std::unexpected(status.error());
    }
    window.context.pane = PaneFormatValues{
        *found, std::move(*status), static_cast<std::uint64_t>(found - window.panes.begin()),
        window.context.window->window.rows, window.context.window->window.columns};
    return {};
}

Result<FormatWindowTarget> capture_format_window(const FormatTargets &targets,
                                                 const FormatSessionTarget &session,
                                                 const WindowLinkSnapshot &link) {
    auto window = ReadWindow::execute(targets.server, {link.window});
    if (!window)
        return std::unexpected(window.error());
    auto layout = ReadWindowLayout::execute(targets.server, {link.window});
    if (!layout)
        return std::unexpected(layout.error());
    auto zoom = ReadWindowZoom::execute(targets.server, {link.window});
    if (!zoom)
        return std::unexpected(zoom.error());
    auto panes = ListPanes::execute(targets.server, {link.window});
    if (!panes)
        return std::unexpected(panes.error());
    std::uint64_t links = 0;
    for (const auto &candidate : targets.sessions) {
        links += static_cast<std::uint64_t>(
            std::ranges::count(candidate.links, link.window, &WindowLinkSnapshot::window));
    }
    TmuxFormatContext context;
    context.hook = targets.hook;
    context.session = session.values;
    context.window_link =
        WindowLinkFormatValues{link, session.current, session.previous, zoom->pane.has_value()};
    context.window = WindowFormatValues{std::move(*window), std::move(*layout), panes->size(),
                                        links, zoom->pane.has_value()};
    FormatWindowTarget captured{std::move(context), std::move(*panes)};
    auto selected = select_format_pane(targets, captured, captured.context.window->window.pane);
    if (!selected)
        return std::unexpected(selected.error());
    return captured;
}

Result<FormatWindowTarget> resolve_format_target(const FormatTargets &targets,
                                                 std::optional<std::string_view> target) {
    if (target && target->starts_with('@')) {
        auto identity = target_identity(target->substr(1));
        if (!identity)
            return std::unexpected(identity.error());
        return resolve_window_identity(targets, WindowId{*identity});
    }
    if (target && target->starts_with('%')) {
        const auto pane = parse_pane_id(*target);
        if (!pane) {
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "invalid pane target identity"});
        }
        std::vector<WindowId> observed;
        for (const auto &session : targets.sessions) {
            for (const auto &link : session.links) {
                if (std::ranges::find(observed, link.window) != observed.end())
                    continue;
                observed.push_back(link.window);
                auto panes = ListPanes::execute(targets.server, {link.window});
                if (!panes)
                    return std::unexpected(panes.error());
                if (std::ranges::find(*panes, *pane, &PaneSnapshot::id) != panes->end()) {
                    auto captured = resolve_window_identity(targets, link.window);
                    if (!captured)
                        return std::unexpected(captured.error());
                    auto selected = select_format_pane(targets, *captured, *pane);
                    if (!selected)
                        return std::unexpected(selected.error());
                    return captured;
                }
            }
        }
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "pane no longer exists"});
    }
    const auto separator = target ? target->find(':') : std::string_view::npos;
    const auto session_target = target ? std::optional{target->substr(0, separator)} : std::nullopt;
    auto session = resolve_format_session(targets, session_target);
    if (!session)
        return std::unexpected(session.error());
    const WindowLinkSnapshot *membership = nullptr;
    std::optional<std::uint32_t> pane_index;
    std::optional<PaneId> selected_pane;
    if (!target && targets.current) {
        const auto current = std::ranges::find((*session)->links, targets.current->window_link,
                                               &WindowLinkSnapshot::id);
        if (current != (*session)->links.end())
            membership = &*current;
        selected_pane = targets.current->pane;
    } else if (separator == std::string_view::npos) {
        const auto current =
            std::ranges::find((*session)->links, (*session)->current, &WindowLinkSnapshot::id);
        if (current != (*session)->links.end())
            membership = &*current;
    } else {
        const auto indices = target->substr(separator + 1);
        const auto pane_separator = indices.find('.');
        auto index = target_index(indices.substr(0, pane_separator));
        if (!index)
            return std::unexpected(index.error());
        const auto link = std::ranges::find((*session)->links, *index, &WindowLinkSnapshot::index);
        if (link != (*session)->links.end())
            membership = &*link;
        if (pane_separator != indices.npos) {
            auto pane = target_index(indices.substr(pane_separator + 1));
            if (!pane)
                return std::unexpected(pane.error());
            pane_index = *pane;
        }
    }
    if (membership == nullptr) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::not_found, "window membership no longer exists"});
    }
    auto captured = capture_format_window(targets, **session, *membership);
    if (!captured)
        return std::unexpected(captured.error());
    if (pane_index) {
        if (*pane_index >= captured->panes.size()) {
            return std::unexpected(
                TmuxError{TmuxErrorCode::not_found, "pane index no longer exists in this window"});
        }
        selected_pane = captured->panes[*pane_index].id;
    }
    if (selected_pane) {
        auto selected = select_format_pane(targets, *captured, *selected_pane);
        if (!selected)
            return std::unexpected(selected.error());
    }
    return captured;
}
} // namespace tmux_cxx::commands
