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

#include "client/operations/open_client_prompt.hpp"

#include "client/attached_client_selection.hpp"
#include "client/client.hpp"
#include "server/state.hpp"

namespace tmux_cxx {
Result<OpenClientPrompt::Response> OpenClientPrompt::execute(Server &server, Request request) {
    auto eligible = AttachedClientSelection::require_terminal(server, request.client);
    if (!eligible) {
        eligible.error().operation = description.id.value;
        return std::unexpected(std::move(eligible.error()));
    }
    if (request.completion.state() != commands::CommandCompletionState::pending)
        return std::unexpected(TmuxError{TmuxErrorCode::closed, "prompt command root has retired",
                                         std::string(description.id.value)});
    auto &client = *server.state_->clients.at(request.client);
    if (client.status.has_prompt())
        return Response{};
    if (!request.context.current) {
        const auto &session = server.state_->sessions.at(*client.session);
        const auto &membership = server.state_->window_links.at(session.current);
        const auto &window = server.state_->windows.at(membership.window);
        request.context.current =
            commands::CommandTarget{session.id, membership.id, window.id, window.active};
    }
    if (!client.key_input.hold_prompt_commands(std::move(request.completion)))
        return std::unexpected(TmuxError{TmuxErrorCode::backpressure,
                                         "client is executing another prompt command group",
                                         std::string(description.id.value)});
    return client.status.begin_prompt(std::move(request.context));
}
} // namespace tmux_cxx
