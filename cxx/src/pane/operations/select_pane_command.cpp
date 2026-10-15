#include "select_pane_command.hpp"

#include "pane/pane_target.hpp"

#include <optional>

namespace tmux_cxx {
namespace {
/** @brief Return the exact stock subset advertised by this command adapter. */
TmuxError select_pane_syntax_error() {
    return {TmuxErrorCode::invalid_argument,
            "supported syntax: " + std::string(SelectPaneCommand::description.syntax)};
}
} // namespace

Result<SelectPaneCommand::Request> SelectPaneCommand::read(std::span<const std::string> arguments) {
    std::optional<PaneId> pane;
    bool preserve_zoom = false;
    for (std::size_t index = 0; index < arguments.size(); ++index) {
        if (arguments[index] == "-Z") {
            if (preserve_zoom) {
                return std::unexpected(select_pane_syntax_error());
            }
            preserve_zoom = true;
        } else if (arguments[index] == "-t") {
            if (pane || ++index == arguments.size()) {
                return std::unexpected(select_pane_syntax_error());
            }
            pane = parse_pane_target(arguments[index]);
            if (!pane) {
                return std::unexpected(select_pane_syntax_error());
            }
        } else {
            return std::unexpected(select_pane_syntax_error());
        }
    }
    if (!pane) {
        return std::unexpected(select_pane_syntax_error());
    }
    return Request{*pane, preserve_zoom};
}

Result<commands::CommandOutcome> SelectPaneCommand::execute(commands::CommandInvocation &invocation,
                                                            Request request) {
    const auto target = resolve_pane_target(invocation, request.pane);
    if (!target)
        return std::unexpected(target.error());
    if (auto selected = SelectPane::execute(invocation.server, request); !selected) {
        return std::unexpected(selected.error());
    }
    if (!target->pane.active)
        invocation.context.current = target->current;
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
