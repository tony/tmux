#include "session/operations/kill_session_command.hpp"

#include "commands/session_target.hpp"

namespace tmux_cxx {
Result<KillSessionCommand::Request>
KillSessionCommand::read(std::span<const std::string> arguments) {
    if (arguments.size() != 2 || arguments[0] != "-t" || arguments[1].empty()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument,
                      "supported syntax: " + std::string(KillSessionCommand::description.syntax)});
    }
    return Request{arguments[1]};
}

Result<commands::CommandOutcome>
KillSessionCommand::execute(commands::CommandInvocation &invocation, Request request) {
    const auto session = commands::resolve_session_target(invocation.server, request.target);
    if (!session) {
        return std::unexpected(session.error());
    }
    const auto removed = KillSession::execute(invocation.server, {*session});
    if (!removed) {
        return std::unexpected(removed.error());
    }
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
