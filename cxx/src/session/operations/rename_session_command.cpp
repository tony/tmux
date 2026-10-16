/*
 * Target-context name expansion follows cmd-rename-session.c at tmux 3.7 revision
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
#include "rename_session_command.hpp"
#include "commands/session_target.hpp"

namespace tmux_cxx {
Result<RenameSessionCommand::Request>
RenameSessionCommand::read(const commands::CommandArguments &arguments) {
    if (!arguments.value('t')) {
        return std::unexpected(TmuxError{
            TmuxErrorCode::invalid_argument,
            "supported syntax: " + std::string(RenameSessionCommand::description.syntax)});
    }
    return Request{std::string(*arguments.value('t')), arguments.positional().front()};
}
Result<commands::CommandOutcome>
RenameSessionCommand::execute(commands::CommandInvocation &invocation, Request request) {
    auto id = commands::resolve_session_target(invocation.server, request.target);
    if (!id) {
        return std::unexpected(id.error());
    }
    auto format = commands::TmuxFormat::compile(request.name);
    if (!format)
        return std::unexpected(format.error());
    auto targets = commands::capture_format_targets(invocation);
    if (!targets)
        return std::unexpected(targets.error());
    auto selected_format =
        commands::resolve_format_target(*targets, "$" + std::to_string(id->value));
    if (!selected_format)
        return std::unexpected(selected_format.error());
    auto name = format->expand(selected_format->context);
    if (!name)
        return std::unexpected(name.error());
    auto renamed = RenameSession::execute(invocation.server, {*id, std::move(*name)});
    if (!renamed) {
        return std::unexpected(renamed.error());
    }
    const auto &target = selected_format->context.session->session;
    const commands::CommandTarget selected{target.id, target.link, target.window, target.pane};
    invocation.after_hook_targets = commands::AfterHookTargets{selected, selected};
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
