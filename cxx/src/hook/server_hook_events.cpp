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

#include "hook/server_hook_events.hpp"

#include "server/state.hpp"
#include "session/session_selection.hpp"

namespace tmux_cxx {
void ServerHookEvents::record(Server &server, const HookDescription &description, SessionId session,
                              std::string name) {
    auto &state = *server.state_;
    if (state.command_queue.suppresses_hook_events())
        return;
    std::optional<commands::CommandTarget> target;
    auto found = state.sessions.find(session);
    if (found == state.sessions.end()) {
        if (const auto recent = SessionSelection::most_recent(server); recent)
            found = state.sessions.find(*recent);
    }
    if (found != state.sessions.end()) {
        const auto snapshot = state.session_snapshot(found->second);
        target =
            commands::CommandTarget{snapshot.id, snapshot.link, snapshot.window, snapshot.pane};
    }
    HookEvent event{description, SessionHookSubject{session, std::move(name)}, target};
    if (auto admitted = state.command_queue.enqueue(event); !admitted)
        state.hook_diagnostics.retain(event, std::move(admitted.error()));
}

void ServerHookEvents::observe(Server &server, const commands::CommandQueueEvent &event) {
    if (event.hook && !event.outcome)
        server.state_->hook_diagnostics.retain(*event.hook, event.outcome.error());
}

const HookDiagnostics &ServerHookEvents::diagnostics(const Server &server) noexcept {
    return server.state_->hook_diagnostics;
}
} // namespace tmux_cxx
