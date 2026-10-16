#include "window_link/operations/previous_window_command.hpp"

#include "commands/session_target.hpp"

namespace tmux_cxx {
Result<PreviousWindowCommand::Request>
PreviousWindowCommand::read(const commands::CommandArguments &arguments) {
    if (!arguments.value('t')) {
        return std::unexpected(TmuxError{
            TmuxErrorCode::invalid_argument,
            "supported syntax: " + std::string(PreviousWindowCommand::description.syntax)});
    }
    return Request{std::string(*arguments.value('t'))};
}
Result<commands::CommandOutcome>
PreviousWindowCommand::execute(commands::CommandInvocation &invocation, Request request) {
    const auto session = commands::resolve_session_target(invocation.server, request.session);
    if (!session) {
        return std::unexpected(session.error());
    }
    const auto links = ListWindowLinks::execute(invocation.server, {*session});
    if (!links) {
        return std::unexpected(links.error());
    }
    if (links->size() < 2) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "no previous window"});
    }
    const auto selected = PreviousWindow::execute(invocation.server, {*session});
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
