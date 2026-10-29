#include "select_window_command.hpp"
#include "commands/session_target.hpp"

namespace tmux_cxx {
Result<SelectWindowCommand::Request>
SelectWindowCommand::read(const commands::CommandArguments &arguments) {
    if (!arguments.value('t')) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument,
                      "supported syntax: " + std::string(SelectWindowCommand::description.syntax)});
    }
    const auto text = *arguments.value('t');
    if (text.starts_with(':')) {
        auto index_text = text.substr(1);
        if (index_text.starts_with('='))
            index_text.remove_prefix(1);
        const auto index = parse_window_index(index_text);
        if (!index)
            return std::unexpected(index.error());
        return Request{std::nullopt, *index};
    }
    auto target = parse_session_window_target(text);
    if (!target)
        return std::unexpected(target.error());
    if (!target->index) {
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "window selection requires an explicit index"});
    }
    return Request{std::move(target->session), *target->index};
}
Result<commands::CommandOutcome>
SelectWindowCommand::execute(commands::CommandInvocation &invocation, Request request) {
    const auto session =
        request.session ? commands::resolve_session_target(invocation.server, *request.session)
                        : commands::resolve_session_target(invocation.server, invocation.context);
    if (!session)
        return std::unexpected(session.error());
    const auto link = resolve_window_link_target(invocation.server, *session, request.index);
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
