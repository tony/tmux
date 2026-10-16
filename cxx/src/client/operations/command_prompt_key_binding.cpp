/*
 * Copyright (c) 2007 Nicholas Marriott <nicholas.marriott@gmail.com>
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

#include "client/operations/command_prompt_key_binding.hpp"

#include "client/client.hpp"
#include "client/client_command_queue.hpp"
#include "server/state.hpp"

namespace tmux_cxx {
Result<key_table::KeyBindingEffect>
CommandPromptKeyBinding::execute(key_table::KeyBindingInvocation &invocation) {
    if (!invocation.command_catalog)
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "command-prompt requires the command catalog"});
    auto queue = ClientCommandQueue::borrow(invocation.server, invocation.client);
    if (!queue)
        return std::unexpected(queue.error());
    auto &input = invocation.server.state_->clients.at(invocation.client)->key_input;
    if (input.prompt_commands_pending())
        return std::unexpected(
            TmuxError{TmuxErrorCode::backpressure, "client is executing a prompt command group"});
    const auto list = commands::CommandList::from_arguments(
        *invocation.command_catalog, std::vector<std::string>{std::string(description.command)});
    if (!list)
        return std::unexpected(list.error());
    const auto &selection = invocation.selection;
    auto root = queue->get().enqueue_observed(
        *list,
        {invocation.client, commands::CommandTarget{selection.session, selection.window_link,
                                                    selection.window, selection.pane}},
        commands::CommandSource::submitted);
    if (!root)
        return std::unexpected(root.error());
    // Serialized admission cannot introduce a competing root after the check above.
    input.hold_prompt_commands(std::move(*root));
    return key_table::KeyBindingEffect::client_prompt_changed;
}
} // namespace tmux_cxx
