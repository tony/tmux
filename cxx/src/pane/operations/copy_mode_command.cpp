#include "pane/operations/copy_mode_command.hpp"

#include "pane/pane_target.hpp"

namespace tmux_cxx {
Result<CopyModeCommand::Request> CopyModeCommand::read(std::span<const std::string> arguments) {
    if (arguments.empty())
        return Request{};
    if (arguments.size() == 2 && arguments[0] == "-t") {
        if (const auto target = parse_pane_target(arguments[1])) {
            return Request{*target};
        }
    }
    return std::unexpected(
        TmuxError{TmuxErrorCode::invalid_argument,
                  "supported syntax: " + std::string(CopyModeCommand::description.syntax)});
}

Result<commands::CommandOutcome> CopyModeCommand::execute(commands::CommandInvocation &invocation,
                                                          Request request) {
    const auto target = resolve_pane_target(invocation, request.target);
    if (!target)
        return std::unexpected(target.error());
    if (auto entered = EnterCopyMode::execute(invocation.server, {target->pane.id}); !entered) {
        return std::unexpected(entered.error());
    }
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
