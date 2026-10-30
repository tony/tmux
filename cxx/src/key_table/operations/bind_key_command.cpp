/* Runtime key commands follow cmd-bind-key.c, cmd-unbind-key.c, and cmd-list-keys.c
 * at tmux 3.4 9ae69c3795ab5ef6b4d760f6398cd9281151f632 and tmux 3.7
 * 81f88f8517c9fc5371b56cf117530c6b477c96ac.
 *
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
#include "key_table/operations/bind_key_command.hpp"

#include "commands/command_list.hpp"
#include "key_table/key_name.hpp"
#include "key_table/server_key_tables.hpp"
#include "server/api_catalogs.hpp"

namespace tmux_cxx {
Result<BindKeyCommand::Request> BindKeyCommand::read(const commands::CommandArguments &arguments) {
    const auto key = key_table::parse_key_name(arguments.positional().front());
    if (!key)
        return std::unexpected(key.error());
    const auto table = arguments.value('T').value_or(arguments.flag('n') ? "root" : "prefix");
    const auto note = arguments.value('N');
    const auto body = arguments.positional().subspan(1);
    return Request{std::string(table), *key,
                   note ? std::optional{std::string(*note)} : std::nullopt,
                   std::vector<std::string>{body.begin(), body.end()}};
}

Result<commands::CommandOutcome> BindKeyCommand::execute(commands::CommandInvocation &invocation,
                                                         Request request) {
    const auto &catalog = ServerApiCatalogs::borrow(invocation.server).stock_commands;
    auto body = request.body.size() == 1
                    ? commands::CommandList::from_control_text(catalog, request.body.front())
                    : commands::CommandList::from_arguments(catalog, request.body);
    if (!body)
        return std::unexpected(body.error());
    const auto bound =
        ServerKeyTables::borrow(invocation.server)
            .bind(request.table, request.key, std::move(*body), std::move(request.note));
    if (!bound)
        return std::unexpected(bound.error());
    if (const auto target =
            commands::resolve_client_command_target(invocation.server, invocation.context))
        invocation.after_hook_targets = commands::AfterHookTargets{*target, *target};
    return commands::CommandOutcome{};
}
} // namespace tmux_cxx
