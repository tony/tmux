#include "window/operations/next_layout_command.hpp"

#include <utility>

namespace tmux_cxx {
Result<NextLayoutCommand::Request> NextLayoutCommand::read(std::span<const std::string> arguments) {
    if (arguments.empty())
        return Request{};
    if (arguments.size() != 2 || arguments[0] != "-t") {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument,
                      "supported syntax: " + std::string(NextLayoutCommand::description.syntax)});
    }
    auto target = parse_session_window_target(arguments[1]);
    if (!target) {
        return std::unexpected(target.error());
    }
    if (!target->index) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "window target requires an explicit index"});
    }
    return Request{std::move(*target)};
}

Result<commands::CommandOutcome> NextLayoutCommand::execute(commands::CommandInvocation &invocation,
                                                            Request request) {
    const auto membership = resolve_window_link_target(invocation, request.target);
    if (!membership) {
        return std::unexpected(membership.error());
    }
    const auto arranged = NextLayout::execute(invocation.server, {membership->window});
    if (!arranged) {
        return std::unexpected(arranged.error());
    }
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
