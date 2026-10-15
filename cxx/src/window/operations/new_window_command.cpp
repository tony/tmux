#include "new_window_command.hpp"

#include "commands/session_target.hpp"
#include "window/window_size.hpp"

namespace tmux_cxx {
namespace {
/** @brief Report the exact implemented new-window grammar. */
TmuxError new_window_syntax_error() {
    return {TmuxErrorCode::invalid_argument,
            "supported syntax: new-window [-d] [-t session[:index]] [-n name] [--] [command]"};
}
} // namespace
Result<NewWindowCommand::Request> NewWindowCommand::read(std::span<const std::string> arguments) {
    std::optional<SessionWindowTarget> target;
    std::optional<std::string> name;
    std::optional<std::string> command;
    bool detached = false;
    for (std::size_t index = 0; index < arguments.size(); ++index) {
        const auto &argument = arguments[index];
        if (argument == "-d") {
            if (detached) {
                return std::unexpected(new_window_syntax_error());
            }
            detached = true;
        } else if (argument == "-t") {
            if (target || ++index == arguments.size()) {
                return std::unexpected(new_window_syntax_error());
            }
            auto parsed = parse_session_window_target(arguments[index]);
            if (!parsed) {
                return std::unexpected(parsed.error());
            }
            target = std::move(*parsed);
        } else if (argument == "-n") {
            if (name || ++index == arguments.size()) {
                return std::unexpected(new_window_syntax_error());
            }
            name = arguments[index];
            if (name->find("#{") != name->npos) {
                return std::unexpected(new_window_syntax_error());
            }
        } else if (argument == "--") {
            if (command || index + 2 < arguments.size())
                return std::unexpected(new_window_syntax_error());
            if (index + 1 < arguments.size())
                command = arguments[++index];
        } else {
            if (argument.starts_with('-') || command || index + 1 != arguments.size()) {
                return std::unexpected(new_window_syntax_error());
            }
            command = argument;
        }
    }
    return Request{std::move(target), std::move(name), command.value_or("/bin/sh"), detached};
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
    if (!request.detached) {
        const auto selected = SelectWindow::execute(invocation.server, {created->id, *size});
        if (!selected) {
            return std::unexpected(selected.error());
        }
        invocation.context.current =
            commands::CommandTarget{selected->id, selected->link, selected->window, selected->pane};
    }
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
