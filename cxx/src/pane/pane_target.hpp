#pragma once

#include "commands/command_context.hpp"

#include <tmux_cxx/identity.hpp>
#include <tmux_cxx/pane/pane_snapshot.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <cstdint>
#include <optional>
#include <string_view>
#include <variant>

namespace tmux_cxx {
namespace commands {
struct CommandInvocation;
}
/** @brief Retain movement through logical pane order relative to the window's active pane. */
struct PaneOffset {
    std::int32_t steps; ///< Nonzero signed pane count; magnitude is at most INT_MAX.
};
using PaneTarget = std::variant<PaneId, PaneOffset>;
///< An exact identity or an offset within the command's resolved window.
inline constexpr std::string_view pane_target_support =
    "pane targets accept exact %pane identities or :.+[N]/:.-[N] offsets from the resolved "
    "window's active pane in logical order; N defaults to one and must be in 1..2147483647; "
    "omission preserves the live queued pane, with attachment then session activity as fallback";
///< Shared target grammar and execution-time ownership for pane command adapters.
inline constexpr std::string_view pane_command_target_support =
    "explicit %pane command targets use the most active containing session and its selected "
    "or lowest-index matching window membership; omitted targets and offsets retain queued "
    "membership";
///< Session ownership for command hooks and session-dependent pane input.
/** @brief Observe a pane and an optional session-qualified membership before command mutation. */
struct ResolvedPaneTarget {
    PaneSnapshot pane; ///< Existing pane, owning window, and actual active-selection state.
    std::optional<commands::CommandTarget>
        current; ///< Resolved membership when known; exact pane IDs can leave membership ambiguous.
};
/** @brief Parse an exact percent-prefixed pane identity without names or partial numbers. */
std::optional<PaneId> parse_pane_id(std::string_view target);
/** @brief Parse an exact pane identity or a bounded signed offset in the default window. */
std::optional<PaneTarget> parse_pane_target(std::string_view target);
/** @brief Resolve omitted panes or active-pane offsets within live queued context, attachment, then
 * session activity.
 * @details Exact identities retain attached-or-sole membership; ambiguous membership stays absent.
 * A stale invoking client fails before either lookup. */
Result<ResolvedPaneTarget> resolve_pane_target(commands::CommandInvocation &invocation,
                                               const std::optional<PaneTarget> &target);
/** @brief Resolve command membership through session activity for exact IDs, preserving queued
 * membership for omitted targets and offsets.
 * @details Select the current matching window link, otherwise its lowest index; caller defaults
 * remain unchanged. */
Result<commands::CommandTarget>
resolve_pane_command_target(commands::CommandInvocation &invocation,
                            const std::optional<PaneTarget> &target);
} // namespace tmux_cxx
