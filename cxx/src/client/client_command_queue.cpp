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

#include "client/client_command_queue.hpp"

#include "client/client.hpp"
#include "server/state.hpp"

namespace tmux_cxx {
Result<std::reference_wrapper<const commands::CommandQueue>>
ClientCommandQueue::borrow(const Server &server, ClientId client) {
    const auto entry = server.state_->clients.find(client);
    if (entry == server.state_->clients.end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client no longer exists"});
    return std::cref(*entry->second->command_queue_);
}

Result<std::reference_wrapper<commands::CommandQueue>> ClientCommandQueue::borrow(Server &server,
                                                                                  ClientId client) {
    const auto entry = server.state_->clients.find(client);
    if (entry == server.state_->clients.end()) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client no longer exists"});
    }
    return std::ref(*entry->second->command_queue_);
}

Result<key_table::KeyBindingEffect>
ClientCommandQueue::admit_key_commands(key_table::KeyBindingInvocation &invocation,
                                       const commands::CommandList &list) {
    Client *client = nullptr;
    if (invocation.client) {
        const auto entry = invocation.server.state_->clients.find(*invocation.client);
        if (entry == invocation.server.state_->clients.end())
            return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client no longer exists"});
        client = entry->second.get();
    }
    if (invocation.ordered_command) {
        // A waiting FIFO head cannot release capacity occupied by later admissions.
        invocation.retry_key_on_backpressure = false;
        const auto &selection = invocation.selection;
        auto inserted = invocation.ordered_command->insert(
            list,
            {invocation.client, commands::CommandTarget{selection.session, selection.window_link,
                                                        selection.window, selection.pane}});
        if (!inserted)
            return std::unexpected(inserted.error());
        if (client) {
            auto root = invocation.ordered_command->completion();
            if (!root)
                return std::unexpected(root.error());
            client->key_input.retain_input_until(std::move(*root));
        }
        return key_table::KeyBindingEffect::client_commands_admitted;
    }
    if (!client)
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "key commands require a client or ordered command"});
    auto queue = borrow(invocation.server, *invocation.client);
    if (!queue)
        return std::unexpected(queue.error());
    auto &input = client->key_input;
    if (input.commands_pending())
        return std::unexpected(
            TmuxError{TmuxErrorCode::backpressure, "client is executing a command group"});
    const auto &selection = invocation.selection;
    auto root = queue->get().enqueue_observed(
        list,
        {invocation.client, commands::CommandTarget{selection.session, selection.window_link,
                                                    selection.window, selection.pane}},
        commands::CommandSource::submitted);
    if (!root)
        return std::unexpected(root.error());
    invocation.retry_key_on_backpressure = false;
    if (root->state() == commands::CommandCompletionState::finished)
        return key_table::KeyBindingEffect::client_selection_unchanged;
    // Serialized admission cannot introduce a competing root after the check above.
    input.retain_input_until(std::move(*root));
    return key_table::KeyBindingEffect::client_commands_admitted;
}

Result<key_table::KeyBindingEffect>
ClientCommandQueue::admit_key_commands(key_table::KeyBindingInvocation &invocation,
                                       std::span<const std::string> arguments) {
    if (!invocation.command_catalog)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "key commands require the command catalog"});
    auto list = commands::CommandList::from_arguments(*invocation.command_catalog, arguments);
    if (!list)
        return std::unexpected(list.error());
    return admit_key_commands(invocation, *list);
}
} // namespace tmux_cxx
