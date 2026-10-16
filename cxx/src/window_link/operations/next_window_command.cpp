#include "window_link/operations/next_window_command.hpp"

#include "commands/session_target.hpp"

namespace tmux_cxx {
Result<NextWindowCommand::Request> NextWindowCommand::read(std::span<const std::string> arguments) {
    if (arguments.size() != 2 || arguments[0] != "-t") {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument,
                      "supported syntax: " + std::string(NextWindowCommand::description.syntax)});
    }
    return Request{arguments[1]};
}
Result<commands::CommandOutcome> NextWindowCommand::execute(commands::CommandInvocation &invocation,
                                                            Request request) {
    const auto session = commands::resolve_session_target(invocation.server, request.session);
    if (!session) {
        return std::unexpected(session.error());
    }
    const auto links = ListWindowLinks::execute(invocation.server, {*session});
    if (!links) {
        return std::unexpected(links.error());
    }
    if (links->size() < 2) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "no next window"});
    }
    const auto selected = NextWindow::execute(invocation.server, {*session});
    if (!selected) {
        return std::unexpected(selected.error());
    }
    invocation.context.current =
        commands::CommandTarget{selected->id, selected->link, selected->window, selected->pane};
    invocation.after_hook_targets =
        commands::AfterHookTargets{*invocation.context.current, invocation.context.current};
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
