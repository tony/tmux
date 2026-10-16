#include "rename_session_command.hpp"
#include "commands/session_target.hpp"

#include <algorithm>

namespace tmux_cxx {
Result<RenameSessionCommand::Request>
RenameSessionCommand::read(const commands::CommandArguments &arguments) {
    if (!arguments.value('t')) {
        return std::unexpected(TmuxError{
            TmuxErrorCode::invalid_argument,
            "supported syntax: " + std::string(RenameSessionCommand::description.syntax)});
    }
    return Request{std::string(*arguments.value('t')), arguments.positional().front()};
}
Result<commands::CommandOutcome>
RenameSessionCommand::execute(commands::CommandInvocation &invocation, Request request) {
    auto id = commands::resolve_session_target(invocation.server, request.target);
    if (!id) {
        return std::unexpected(id.error());
    }
    const auto sessions = ListSessions::execute(invocation.server, {});
    if (!sessions)
        return std::unexpected(sessions.error());
    const auto target = std::ranges::find(*sessions, *id, &SessionSnapshot::id);
    if (target == sessions->end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "session no longer exists"});
    auto renamed = RenameSession::execute(invocation.server, {*id, std::move(request.name)});
    if (!renamed) {
        return std::unexpected(renamed.error());
    }
    const commands::CommandTarget selected{target->id, target->link, target->window, target->pane};
    invocation.after_hook_targets = commands::AfterHookTargets{selected, selected};
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
