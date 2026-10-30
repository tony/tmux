#include "split_window_command.hpp"

#include "pane/pane_target.hpp"

#include <optional>

namespace tmux_cxx {
namespace {
/** @brief Return the exact stock subset advertised by this command adapter. */
TmuxError split_window_syntax_error() {
    return {TmuxErrorCode::invalid_argument,
            "supported syntax: " + std::string(SplitWindowCommand::description.syntax)};
}
} // namespace

Result<SplitWindowCommand::Request>
SplitWindowCommand::read(const commands::CommandArguments &arguments) {
    if (arguments.flag('h') && arguments.flag('v'))
        return std::unexpected(split_window_syntax_error());
    std::optional<PaneTarget> target;
    if (const auto text = arguments.value('t')) {
        target = parse_pane_target(*text);
        if (!target)
            return std::unexpected(split_window_syntax_error());
    }
    return Request{target,
                   arguments.flag('h') ? PaneSplitOrientation::left_right
                                       : PaneSplitOrientation::top_bottom,
                   arguments.positional().empty() ? "/bin/sh" : arguments.positional().front(),
                   arguments.flag('Z') != nullptr};
}

Result<commands::CommandOutcome>
SplitWindowCommand::execute(commands::CommandInvocation &invocation, Request request) {
    auto target = resolve_pane_command_target(invocation, request.target);
    if (!target)
        return std::unexpected(target.error());
    auto split =
        SplitPane::execute(invocation.server, {target->pane, request.orientation,
                                               std::move(request.command), request.zoom_new_pane});
    if (!split) {
        return std::unexpected(split.error());
    }
    target->pane = split->id;
    invocation.context.current = *target;
    invocation.after_hook_targets = commands::AfterHookTargets{*target, *target};
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
