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
#include "session/session_selection.hpp"

#include <tmux_cxx/server/server.hpp>

#include <algorithm>

namespace tmux_cxx {
Result<void> HookEvent::deliver(commands::CommandInvocation &invocation) const {
    auto selected = facts.target;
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
    return insert_hook_commands(invocation, invocation.context.hook, selected, selected);
}
} // namespace tmux_cxx
