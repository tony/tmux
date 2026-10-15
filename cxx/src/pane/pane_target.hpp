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
        current; ///< Attached or sole containing session; absent for ambiguous linked windows.
};
/** @brief Parse an exact percent-prefixed pane identity without names or partial numbers. */
std::optional<PaneId> parse_pane_target(std::string_view target);
/** @brief Resolve a pane through typed topology queries without selecting a session by queue
 * current or activity guesses. */
Result<ResolvedPaneTarget> resolve_pane_target(commands::CommandInvocation &invocation,
                                               PaneId pane);
} // namespace tmux_cxx
