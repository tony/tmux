/* Hook scope and array behavior reference options.c at tmux 3.7
 * 81f88f8517c9fc5371b56cf117530c6b477c96ac. */
/*
 * Copyright (c) 2008 Nicholas Marriott <nicholas.marriott@gmail.com>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF MIND, USE, DATA OR PROFITS, WHETHER
 * IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING
 * OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */
#include "hook/hook_command_target.hpp"

#include "commands/session_target.hpp"
#include "pane/pane_target.hpp"
#include "server/api_catalogs.hpp"
#include "session/session_selection.hpp"
#include "window_link/window_target.hpp"

#include <algorithm>
#include <charconv>
#include <limits>
#include <utility>

namespace tmux_cxx {
namespace {
/** @brief Select the requested table from a validated session, window, and pane relationship. */
HookOwner hook_owner(HookScope scope, SessionId session, WindowId window, PaneId pane) {
    switch (scope) {
    case HookScope::session:
        return SessionHooks{session};
    case HookScope::window:
        return WindowHooks{window};
    case HookScope::pane:
        return PaneHooks{pane};
    }
    std::unreachable();
}

/** @brief Select the recent containing session and its current or first matching membership. */
Result<commands::CommandTarget> window_hook_target(const Server &server, WindowId window,
                                                   PaneId pane) {
    const auto session = SessionSelection::most_recent(server, window);
    if (!session)
        return std::unexpected(session.error());
    const auto sessions = server.sessions();
    const auto selected = std::ranges::find(sessions, *session, &SessionSnapshot::id);
    const auto links = server.window_links(*session);
    if (!links)
        return std::unexpected(links.error());
    auto membership = std::ranges::find(*links, selected->link, &WindowLinkSnapshot::id);
    if (membership == links->end() || membership->window != window)
        membership = std::ranges::find(*links, window, &WindowLinkSnapshot::window);
    if (membership == links->end())
        return std::unexpected(
            TmuxError{TmuxErrorCode::not_found, "hook window has no session membership"});
    return commands::CommandTarget{*session, membership->id, window, pane};
}

/** @brief Parse one explicit positive window identity without accepting partial or overflowed
 * values. */
Result<WindowId> hook_window_identity(std::string_view digits) {
    std::uint64_t value = 0;
    const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
    if (error != std::errc{} || end != digits.data() + digits.size() || value == 0)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "invalid hook window target"});
    return WindowId{value};
}
} // namespace

Result<HookOwner> resolve_hook_assignment_owner(commands::CommandInvocation &invocation,
                                                const HookCommandTarget &target,
                                                std::optional<std::string_view> name) {
    HookScope scope = target.pane     ? HookScope::pane
                      : target.window ? HookScope::window
                                      : HookScope::session;
    if (name) {
        const auto *declaration = ServerApiCatalogs::borrow(invocation.server).hooks.find(*name);
        if (!declaration)
            return std::unexpected(
                TmuxError{TmuxErrorCode::unsupported, "unsupported hook declaration"});
        scope = declaration->scope;
        if (scope == HookScope::pane && !target.pane)
            scope = HookScope::window;
    }
    if (target.global && scope != HookScope::pane) {
        if (scope == HookScope::session)
            return GlobalSessionHooks{};
        return GlobalWindowHooks{};
    }
    const auto selected = resolve_hook_target(
        invocation, target.text ? std::optional<std::string_view>{*target.text} : std::nullopt);
    if (!selected)
        return std::unexpected(selected.error());
    return hook_owner(scope, selected->session, selected->window, selected->pane);
}

Result<commands::CommandTarget> resolve_hook_target(commands::CommandInvocation &invocation,
                                                    std::optional<std::string_view> text) {
    if (!text && invocation.context.current) {
        const auto live =
            commands::command_target_is_live(invocation.server, *invocation.context.current);
        if (!live)
            return std::unexpected(live.error());
        if (*live) {
            return *invocation.context.current;
        }
    }
    if (text && text->starts_with('%')) {
        const auto pane = parse_pane_id(*text);
        if (!pane)
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "invalid hook pane target"});
        const auto resolved = resolve_pane_target(invocation, *pane);
        if (!resolved)
            return std::unexpected(resolved.error());
        return window_hook_target(invocation.server, resolved->pane.window, *pane);
    }
    if (text && text->starts_with('@')) {
        const auto identity = hook_window_identity(text->substr(1));
        if (!identity)
            return std::unexpected(identity.error());
        const auto window = invocation.server.window(*identity);
        if (!window)
            return std::unexpected(window.error());
        return window_hook_target(invocation.server, window->id, window->pane);
    }
    std::optional<std::uint32_t> pane_index;
    std::optional<SessionWindowTarget> explicit_target;
    if (text) {
        const auto colon = text->find(':');
        const auto dot = colon == text->npos ? text->npos : text->find('.', colon + 1);
        const auto parsed = parse_session_window_target(text->substr(0, dot));
        if (!parsed)
            return std::unexpected(parsed.error());
        explicit_target = *parsed;
        if (dot != text->npos) {
            const auto digits = text->substr(dot + 1);
            std::uint32_t index = 0;
            const auto [end, error] =
                std::from_chars(digits.data(), digits.data() + digits.size(), index);
            if (error != std::errc{} || end != digits.data() + digits.size() ||
                index > static_cast<std::uint32_t>(std::numeric_limits<int>::max()))
                return std::unexpected(
                    TmuxError{TmuxErrorCode::invalid_argument, "invalid hook pane index"});
            pane_index = index;
        }
    }
    const auto session =
        explicit_target
            ? commands::resolve_session_target(invocation.server, explicit_target->session)
            : commands::resolve_session_target(invocation.server, invocation.context);
    if (!session)
        return std::unexpected(session.error());
    const auto sessions = invocation.server.sessions();
    const auto selected = std::ranges::find(sessions, *session, &SessionSnapshot::id);
    if (selected == sessions.end())
        return std::unexpected(
            TmuxError{TmuxErrorCode::not_found, "hook session no longer exists"});
    auto window = selected->window;
    auto pane = selected->pane;
    auto membership = selected->link;
    if (explicit_target && explicit_target->index) {
        const auto link = resolve_window_link_target(invocation.server, *explicit_target);
        if (!link)
            return std::unexpected(link.error());
        window = link->window;
        membership = link->id;
        const auto snapshot = invocation.server.window(window);
        if (!snapshot)
            return std::unexpected(snapshot.error());
        pane = snapshot->pane;
    }
    if (pane_index) {
        const auto panes = invocation.server.panes(window);
        if (!panes)
            return std::unexpected(panes.error());
        if (*pane_index >= panes->size())
            return std::unexpected(
                TmuxError{TmuxErrorCode::not_found, "hook pane index no longer exists"});
        pane = (*panes)[*pane_index].id;
    }
    return commands::CommandTarget{*session, membership, window, pane};
}
Result<std::optional<commands::CommandTarget>>
resolve_command_hook_target(commands::CommandInvocation &invocation,
                            std::optional<std::string_view> text) {
    if (text && text->empty())
        text.reset();
    const auto target = resolve_hook_target(invocation, text);
    if (target)
        return *target;
    if (target.error().code != TmuxErrorCode::not_found &&
        target.error().code != TmuxErrorCode::invalid_argument)
        return std::unexpected(target.error());
    const auto fallback =
        commands::resolve_default_command_target(invocation.server, invocation.context);
    if (fallback)
        return *fallback;
    if (fallback.error().code == TmuxErrorCode::not_found)
        return std::nullopt;
    return std::unexpected(fallback.error());
}
} // namespace tmux_cxx
