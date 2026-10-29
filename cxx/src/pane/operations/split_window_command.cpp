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
SplitWindowCommand::read(std::span<const std::string> arguments) {
    std::optional<PaneTarget> target;
    std::optional<PaneSplitOrientation> explicit_orientation;
    std::optional<std::string> command;
    bool zoom_new_pane = false;
    for (std::size_t index = 0; index < arguments.size(); ++index) {
        const auto &argument = arguments[index];
        if (argument == "-h" || argument == "-v") {
            if (explicit_orientation) {
                return std::unexpected(split_window_syntax_error());
            }
            explicit_orientation = argument == "-h" ? PaneSplitOrientation::left_right
                                                    : PaneSplitOrientation::top_bottom;
            continue;
        }
        if (argument == "-Z") {
            if (zoom_new_pane) {
                return std::unexpected(split_window_syntax_error());
            }
            zoom_new_pane = true;
            continue;
        }
        if (argument == "-t") {
            if (target || ++index == arguments.size()) {
                return std::unexpected(split_window_syntax_error());
            }
            target = parse_pane_target(arguments[index]);
            if (!target) {
                return std::unexpected(split_window_syntax_error());
            }
            continue;
        }
        if (argument.starts_with('-') || command || index + 1 != arguments.size()) {
            return std::unexpected(split_window_syntax_error());
        }
        command = argument;
    }
    return Request{target, explicit_orientation.value_or(PaneSplitOrientation::top_bottom),
                   command.value_or("/bin/sh"), zoom_new_pane};
}

Result<commands::CommandOutcome>
SplitWindowCommand::execute(commands::CommandInvocation &invocation, Request request) {
    auto target = resolve_pane_target(invocation, request.target);
    if (!target)
        return std::unexpected(target.error());
    auto split =
        SplitPane::execute(invocation.server, {target->pane.id, request.orientation,
                                               std::move(request.command), request.zoom_new_pane});
    if (!split) {
        return std::unexpected(split.error());
    }
    if (target->current)
        target->current->pane = split->id;
    invocation.context.current = target->current;
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
