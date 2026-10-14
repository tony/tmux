#include "list_sessions_command.hpp"
#include "commands/tmux_format.hpp"

#include <algorithm>

namespace tmux_cxx {
Result<ListSessionsCommand::Request>
ListSessionsCommand::read(std::span<const std::string> arguments) {
    if (arguments.empty()) {
        return Request{"#{session_name}"};
    }
    if (arguments.size() == 2 && arguments[0] == "-F") {
        return Request{arguments[1]};
    }
    return std::unexpected(
        TmuxError{TmuxErrorCode::invalid_argument, "unsupported list-sessions option"});
}
Result<commands::CommandOutcome>
ListSessionsCommand::execute(commands::CommandInvocation &invocation, Request request) {
    auto format = commands::TmuxFormat::compile(request.expression);
    if (!format)
        return std::unexpected(format.error());
    auto targets = commands::capture_format_targets(invocation);
    if (!targets) {
        return std::unexpected(targets.error());
    }
    std::string command_output;
    std::uint64_t ordinal = 0;
    for (const auto &session : targets->sessions) {
        const auto current =
            std::ranges::find(session.links, session.current, &WindowLinkSnapshot::id);
        if (current == session.links.end()) {
            return std::unexpected(
                TmuxError{TmuxErrorCode::not_found, "current session membership no longer exists"});
        }
        auto window = commands::capture_format_window(*targets, session, *current);
        if (!window) {
            return std::unexpected(window.error());
        }
        window->context.line = ordinal++;
        auto line = format->expand(window->context);
        if (!line) {
            return std::unexpected(line.error());
        }
        if (auto appended = commands::append_command_output(command_output, *line); !appended)
            return std::unexpected(appended.error());
        if (auto appended = commands::append_command_output(command_output, "\n"); !appended)
            return std::unexpected(appended.error());
    }
    return commands::CommandOutcome{std::move(command_output),
                                    commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
