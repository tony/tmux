#pragma once

#include "commands/command_context.hpp"

#include <tmux_cxx/identity.hpp>
#include <tmux_cxx/pane/pane_snapshot.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <optional>
#include <string_view>

namespace tmux_cxx {
namespace commands {
struct CommandInvocation;
}
/** @brief Observe a pane and an optional session-qualified membership before command mutation. */
struct ResolvedPaneTarget {
    PaneSnapshot pane; ///< Existing pane, owning window, and actual active-selection state.
    std::optional<commands::CommandTarget>
        current; ///< Exact default membership, or attached/sole membership for an explicit pane.
};
/** @brief Parse an exact percent-prefixed pane identity without names or partial numbers. */
std::optional<PaneId> parse_pane_target(std::string_view target);
/** @brief Resolve omitted targets from live queued context, attachment, then session activity.
 * @details Explicit panes retain attached-or-sole membership; ambiguous membership stays absent.
 * A stale invoking client fails before either lookup. */
Result<ResolvedPaneTarget> resolve_pane_target(commands::CommandInvocation &invocation,
                                               std::optional<PaneId> pane);
} // namespace tmux_cxx
