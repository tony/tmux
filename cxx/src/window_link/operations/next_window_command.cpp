#include "window_link/operations/next_window_command.hpp"

#include "commands/session_target.hpp"

namespace tmux_cxx {
Result<NextWindowCommand::Request>
NextWindowCommand::read(const commands::CommandArguments &arguments) {
    const auto target = arguments.value('t');
    return Request{target ? std::optional{std::string(*target)} : std::nullopt};
}
Result<commands::CommandOutcome> NextWindowCommand::execute(commands::CommandInvocation &invocation,
                                                            Request request) {
    const auto session =
        request.session ? commands::resolve_session_target(invocation.server, *request.session)
                        : commands::resolve_session_target(invocation.server, invocation.context);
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
