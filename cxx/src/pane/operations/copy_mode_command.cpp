#include "pane/operations/copy_mode_command.hpp"

#include "pane/pane_target.hpp"

namespace tmux_cxx {
Result<CopyModeCommand::Request>
CopyModeCommand::read(const commands::CommandArguments &arguments) {
    Request request{};
    if (const auto text = arguments.value('t')) {
        request.target = parse_pane_target(*text);
        if (!request.target)
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument,
                          "supported syntax: " + std::string(description.syntax)});
    }
    return request;
}

Result<commands::CommandOutcome> CopyModeCommand::execute(commands::CommandInvocation &invocation,
                                                          Request request) {
    const auto target = resolve_pane_command_target(invocation, request.target);
    if (!target)
        return std::unexpected(target.error());
    if (auto entered = EnterCopyMode::execute(invocation.server, {target->pane}); !entered) {
        return std::unexpected(entered.error());
    }
    invocation.after_hook_targets = commands::AfterHookTargets{*target, *target};
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
