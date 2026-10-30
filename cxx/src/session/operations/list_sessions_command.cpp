#include "list_sessions_command.hpp"
#include "commands/tmux_format.hpp"

#include <algorithm>

namespace tmux_cxx {
Result<ListSessionsCommand::Request>
ListSessionsCommand::read(const commands::CommandArguments &arguments) {
    return Request{std::string(arguments.value('F').value_or("#{session_name}"))};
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
    if (const auto target =
            commands::resolve_client_command_target(invocation.server, invocation.context))
        invocation.after_hook_targets = commands::AfterHookTargets{*target, *target};
    return commands::CommandOutcome{std::move(command_output),
                                    commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
