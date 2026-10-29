/*
 * Target-context name expansion follows cmd-rename-window.c at tmux 3.7 revision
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
#include "window/operations/rename_window_command.hpp"

#include <utility>

namespace tmux_cxx {
Result<RenameWindowCommand::Request>
RenameWindowCommand::read(const commands::CommandArguments &arguments) {
    if (!arguments.value('t')) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument,
                      "supported syntax: " + std::string(RenameWindowCommand::description.syntax)});
    }
    auto target = parse_session_window_target(*arguments.value('t'));
    if (!target) {
        return std::unexpected(target.error());
    }
    return Request{std::move(*target), arguments.positional().front()};
}

Result<commands::CommandOutcome>
RenameWindowCommand::execute(commands::CommandInvocation &invocation, Request request) {
    const auto membership = resolve_window_link_target(invocation.server, request.target);
    if (!membership) {
        return std::unexpected(membership.error());
    }
    auto targets = commands::capture_format_targets(invocation);
    if (!targets)
        return std::unexpected(targets.error());
    auto selected_format =
        commands::resolve_format_target(*targets, "$" + std::to_string(membership->session.value) +
                                                      ":" + std::to_string(membership->index));
    if (!selected_format)
        return std::unexpected(selected_format.error());
    auto format = commands::TmuxFormat::compile(request.name);
    if (!format)
        return std::unexpected(format.error());
    auto name = format->expand(selected_format->context);
    if (!name)
        return std::unexpected(name.error());
    const auto renamed =
        RenameWindow::execute(invocation.server, {membership->window, std::move(*name)});
    if (!renamed) {
        return std::unexpected(renamed.error());
    }
    const commands::CommandTarget selected{membership->session, membership->id, membership->window,
                                           selected_format->context.pane->pane.id};
    invocation.after_hook_targets = commands::AfterHookTargets{selected, selected};
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
