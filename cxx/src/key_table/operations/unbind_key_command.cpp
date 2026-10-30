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
#include "key_table/operations/unbind_key_command.hpp"

#include "key_table/key_name.hpp"
#include "key_table/server_key_tables.hpp"

namespace tmux_cxx {
Result<UnbindKeyCommand::Request>
UnbindKeyCommand::read(const commands::CommandArguments &arguments) {
    const auto all = arguments.flag('a') != nullptr;
    if (all != arguments.positional().empty())
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, all ? "key given with -a" : "missing key"});
    std::optional<std::string> key;
    if (!all) {
        const auto parsed = key_table::parse_key_name(arguments.positional().front());
        if (!parsed)
            return std::unexpected(parsed.error());
        key = key_table::key_name(*parsed);
    }
    const auto table = arguments.value('T').value_or(arguments.flag('n') ? "root" : "prefix");
    return Request{std::string(table), std::move(key), arguments.flag('T') != nullptr};
}

Result<commands::CommandOutcome> UnbindKeyCommand::execute(commands::CommandInvocation &invocation,
                                                           Request request) {
    if (!request.key) {
        const auto removed = RemoveKeyTable::execute(invocation.server, {std::move(request.table)});
        if (!removed)
            return std::unexpected(removed.error());
        if (!*removed)
            return std::unexpected(TmuxError{TmuxErrorCode::not_found, "key table does not exist"});
    } else {
        if (request.explicit_table &&
            !ServerKeyTables::borrow(invocation.server).find(request.table))
            return std::unexpected(TmuxError{TmuxErrorCode::not_found, "key table does not exist"});
        const auto removed = UnbindKey::execute(
            invocation.server, {std::move(request.table), std::move(*request.key)});
        if (!removed)
            return std::unexpected(removed.error());
    }
    if (const auto target =
            commands::resolve_client_command_target(invocation.server, invocation.context))
        invocation.after_hook_targets = commands::AfterHookTargets{*target, *target};
    return commands::CommandOutcome{};
}
} // namespace tmux_cxx
