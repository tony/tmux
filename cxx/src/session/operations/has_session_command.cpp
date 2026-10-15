#include "session/operations/has_session_command.hpp"

#include "commands/session_target.hpp"

namespace tmux_cxx {
Result<HasSessionCommand::Request> HasSessionCommand::read(std::span<const std::string> arguments) {
    if (arguments.size() != 2 || arguments[0] != "-t" || arguments[1].empty()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument,
                      "supported syntax: " + std::string(HasSessionCommand::description.syntax)});
    }
    return Request{arguments[1]};
}

Result<commands::CommandOutcome> HasSessionCommand::execute(commands::CommandInvocation &invocation,
                                                            Request request) {
    const auto session = commands::resolve_session_target(invocation.server, request.target);
    if (!session) {
        return std::unexpected(session.error());
    }
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
