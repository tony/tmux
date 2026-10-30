/* Client table selection follows cmd-switch-client.c and cmd-find.c at tmux 3.7
 * 81f88f8517c9fc5371b56cf117530c6b477c96ac; only attached terminal paths are supported.
 *
 * Copyright (c) 2007, 2015 Nicholas Marriott <nicholas.marriott@gmail.com>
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
#include "client/operations/select_client_key_table_command.hpp"

#include "client/attached_client_selection.hpp"

namespace tmux_cxx {
Result<SelectClientKeyTableCommand::Request>
SelectClientKeyTableCommand::read(const commands::CommandArguments &arguments) {
    const auto table = arguments.value('T');
    const auto client = arguments.value('c');
    if (!table || table->empty() || (client && client->empty()))
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument,
                      "switch-client requires a nonempty table and optional client target"});
    return Request{std::string(*table),
                   client ? std::optional{std::string(*client)} : std::nullopt};
}

Result<commands::CommandOutcome>
SelectClientKeyTableCommand::execute(commands::CommandInvocation &invocation, Request request) {
    const auto client =
        request.client ? AttachedClientSelection::resolve_target(invocation.server, *request.client)
                       : AttachedClientSelection::resolve(invocation.server, invocation.context);
    if (!client)
        return std::unexpected(client.error());
    const auto selected =
        SelectClientKeyTable::execute(invocation.server, {*client, std::move(request.table)});
    if (!selected)
        return std::unexpected(selected.error());
    return commands::CommandOutcome{};
}
} // namespace tmux_cxx
