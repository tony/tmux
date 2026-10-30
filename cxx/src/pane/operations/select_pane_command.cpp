#include "select_pane_command.hpp"

#include "pane/pane_target.hpp"

#include <algorithm>
#include <optional>

namespace tmux_cxx {
namespace {
/** @brief Return the exact stock subset advertised by this command adapter. */
TmuxError select_pane_syntax_error() {
    return {TmuxErrorCode::invalid_argument,
            "supported syntax: " + std::string(SelectPaneCommand::description.syntax)};
}
} // namespace

Result<SelectPaneCommand::Request>
SelectPaneCommand::read(const commands::CommandArguments &arguments) {
    std::optional<PaneTarget> target;
    if (const auto text = arguments.value('t')) {
        target = parse_pane_target(*text);
        if (!target)
            return std::unexpected(select_pane_syntax_error());
    }
    return Request{target, arguments.flag('Z') != nullptr};
}

Result<commands::CommandOutcome> SelectPaneCommand::execute(commands::CommandInvocation &invocation,
                                                            Request request) {
    const auto target = resolve_pane_command_target(invocation, request.target);
    if (!target)
        return std::unexpected(target.error());
    const auto panes = ListPanes::execute(invocation.server, {target->window});
    if (!panes)
        return std::unexpected(panes.error());
    const auto pane = std::ranges::find(*panes, target->pane, &PaneSnapshot::id);
    if (pane == panes->end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "pane no longer exists"});
    if (auto selected =
            SelectPane::execute(invocation.server, {target->pane, request.preserve_zoom});
        !selected) {
        return std::unexpected(selected.error());
    }
    if (!pane->active) {
        invocation.context.current = *target;
        invocation.after_hook_targets = commands::AfterHookTargets{*target, *target};
    }
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
