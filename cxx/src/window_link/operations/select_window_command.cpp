#include "select_window_command.hpp"

namespace tmux_cxx {
Result<SelectWindowCommand::Request>
SelectWindowCommand::read(std::span<const std::string> arguments) {
    if (arguments.size() != 2 || arguments[0] != "-t") {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument,
                      "supported syntax: " + std::string(SelectWindowCommand::description.syntax)});
    }
    auto target = parse_session_window_target(arguments[1]);
    if (target && !target->index) {
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "window selection requires an explicit index"});
    }
    return target;
}
Result<commands::CommandOutcome>
SelectWindowCommand::execute(commands::CommandInvocation &invocation, Request request) {
    const auto link = resolve_window_link_target(invocation.server, request);
    if (!link) {
        return std::unexpected(link.error());
    }
    const auto previous = ReadSessionWindowSelection::execute(invocation.server, {link->session});
    if (!previous) {
        return std::unexpected(previous.error());
    }
    const auto selected = SelectWindow::execute(invocation.server, {link->id});
    if (!selected) {
        return std::unexpected(selected.error());
    }
    if (previous->current_link != selected->link) {
        invocation.context.current =
            commands::CommandTarget{selected->id, selected->link, selected->window, selected->pane};
    }
    invocation.after_hook_targets =
        commands::AfterHookTargets{{selected->id, selected->link, selected->window, selected->pane},
                                   invocation.context.current};
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
