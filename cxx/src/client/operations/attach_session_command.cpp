#include "attach_session_command.hpp"

#include "commands/session_target.hpp"
#include "session/session_selection.hpp"

#include <algorithm>

namespace tmux_cxx {
Result<AttachSessionCommand::Request>
AttachSessionCommand::read(std::span<const std::string> arguments) {
    if (arguments.empty())
        return Request{};
    if (arguments.size() != 2 || arguments[0] != "-t" || arguments[1].empty()) {
        return std::unexpected(TmuxError{
            TmuxErrorCode::invalid_argument,
            "supported syntax: " + std::string(AttachSessionCommand::description.syntax)});
    }
    return Request{arguments[1]};
}

Result<commands::CommandOutcome>
AttachSessionCommand::execute(commands::CommandInvocation &invocation, Request request) {
    if (!invocation.context.client) {
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "attach-session requires an invoking client"});
    }
    auto session =
        request.target
            ? commands::resolve_session_target(invocation.server, *request.target)
            : SessionSelection::attachment_target(invocation.server, invocation.context.client);
    if (!session) {
        return std::unexpected(session.error());
    }
    const auto sessions = ListSessions::execute(invocation.server, {});
    if (!sessions) {
        return std::unexpected(sessions.error());
    }
    const auto target = std::ranges::find(*sessions, *session, &SessionSnapshot::id);
    if (target == sessions->end()) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "session no longer exists"});
    }
    auto attached =
        AttachClient::execute(invocation.server, {*invocation.context.client, *session});
    if (!attached) {
        return std::unexpected(attached.error());
    }
    invocation.context.current =
        commands::CommandTarget{target->id, target->link, target->window, target->pane};
    return commands::CommandOutcome{"", commands::ClientContinuation::attached};
}
} // namespace tmux_cxx
