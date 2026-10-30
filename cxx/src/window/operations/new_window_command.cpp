#include "new_window_command.hpp"

#include "commands/session_target.hpp"
#include "window/window_size.hpp"

namespace tmux_cxx {
namespace {
/** @brief Report the exact implemented new-window grammar. */
TmuxError new_window_syntax_error() {
    return {TmuxErrorCode::invalid_argument,
            "supported syntax: " + std::string(NewWindowCommand::description.syntax)};
}
} // namespace
Result<NewWindowCommand::Request>
NewWindowCommand::read(const commands::CommandArguments &arguments) {
    std::optional<SessionWindowTarget> target;
    std::optional<std::string> name;
    if (const auto text = arguments.value('t')) {
        auto parsed = parse_session_window_target(*text);
        if (!parsed)
            return std::unexpected(parsed.error());
        target = std::move(*parsed);
    }
    if (const auto text = arguments.value('n')) {
        if (text->find("#{") != text->npos)
            return std::unexpected(new_window_syntax_error());
        name = std::string(*text);
    }
    return Request{std::move(target), std::move(name),
                   arguments.positional().empty() ? "/bin/sh" : arguments.positional().front(),
                   arguments.flag('d') != nullptr};
}
Result<commands::CommandOutcome> NewWindowCommand::execute(commands::CommandInvocation &invocation,
                                                           Request request) {
    const auto session =
        request.target
            ? commands::resolve_session_target(invocation.server, request.target->session)
            : commands::resolve_session_target(invocation.server, invocation.context);
    if (!session) {
        return std::unexpected(session.error());
    }
    const auto size = LatestClientWindowSize::initial_size(invocation.server, *session,
                                                           invocation.context.client);
    if (!size)
        return std::unexpected(size.error());
    const auto created = CreateWindow::execute(
        invocation.server, {*session, request.target ? request.target->index : std::nullopt,
                            std::move(request.name), std::move(request.command), *size});
    if (!created) {
        return std::unexpected(created.error());
    }
    const auto window = ReadWindow::execute(invocation.server, {created->window});
    if (!window)
        return std::unexpected(window.error());
    const commands::CommandTarget target{created->session, created->id, created->window,
                                         window->pane};
    if (!request.detached) {
        const auto selected = SelectWindow::execute(invocation.server, {created->id, *size});
        if (!selected) {
            return std::unexpected(selected.error());
        }
        invocation.context.current = target;
    }
    invocation.after_hook_targets = commands::AfterHookTargets{target, target};
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
