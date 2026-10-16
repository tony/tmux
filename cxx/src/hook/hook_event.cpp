/*
 * Copyright (c) 2012 George Nachman <tmux@georgester.com>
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

#include "hook/hook_event.hpp"

#include "commands/command.hpp"
#include "hook/server_hook_tables.hpp"
#include "session/session_selection.hpp"

#include <tmux_cxx/server/server.hpp>

#include <algorithm>
#include <concepts>

namespace tmux_cxx {
std::size_t HookEvent::text_bytes() const noexcept {
    return description.name.size() + 1 +
           std::visit(
               /** @brief Charge the copied subject name and its terminator. */
               [](const auto &value) {
                   if constexpr (std::same_as<std::decay_t<decltype(value)>, PaneHookSubject>)
                       return value.window.name.size() + 1;
                   else
                       return value.name.size() + 1;
               },
               subject);
}

Result<void> HookEvent::deliver(commands::CommandInvocation &invocation) const {
    auto selected = target;
    if (selected) {
        const auto live = commands::command_target_is_live(invocation.server, *selected);
        if (!live)
            return std::unexpected(live.error());
        if (!*live)
            selected.reset();
    }
    if (!selected) {
        const auto recent = SessionSelection::most_recent(invocation.server);
        if (!recent && recent.error().code != TmuxErrorCode::not_found)
            return std::unexpected(recent.error());
        if (recent) {
            const auto sessions = invocation.server.sessions();
            const auto session = std::ranges::find(sessions, *recent, &SessionSnapshot::id);
            if (session != sessions.end())
                selected = commands::CommandTarget{session->id, session->link, session->window,
                                                   session->pane};
        }
    }
    auto members = ServerHookTables::select(invocation.server, description, selected);
    if (!members)
        return std::unexpected(members.error());
    std::vector<commands::CommandList> lists;
    lists.reserve(members->size());
    for (auto &[index, list] : *members) {
        (void)index;
        lists.push_back(std::move(list));
    }
    auto context = invocation.context;
    context.current = selected;
    return invocation.insert(lists, std::move(context));
}
} // namespace tmux_cxx
