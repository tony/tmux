#pragma once

#include "commands/command_description.hpp"
#include "pane/copy_mode.hpp"
#include "pane/operations/copy_mode_command_catalog.hpp"

#include <optional>

namespace tmux_cxx {
/** @brief Retain declared send-keys actions independently of their execution-time pane target. */
struct SendKeysCommand {
    /** @brief Own validated action semantics while deferring omitted pane selection. */
    struct Request {
        std::optional<PaneId> pane; ///< Exact pane identity, or the live command default.
        CopyModeAction action; ///< Typed action and count prepared once without a pane identity.
    };
    static constexpr std::array<std::string_view, 1> aliases{
        "send"}; ///< Exact stock alternate spelling.
    static constexpr std::string_view syntax = "send-keys -X [-N positive-count] [-t %pane] action";
    ///< Exact supported mode-action grammar.
    static constexpr std::array<std::string_view, 5> notes{
        copy_mode_action_support, copy_mode_action_limits, copy_selection_size_support,
        copy_mode_selection_support,
        "send-keys requires -X and a registered action; optional -t selects an exact "
        "percent-prefixed pane; omission uses live queued context, client attachment, then session "
        "activity; ordinary key injection is unsupported"};
    ///< Shared and command-owned support facts retained by the frozen catalog.
    static const commands::CommandDescription description;
    ///< Immutable stock spelling and dependencies derived from the copy-command catalog.
    /** @brief Require -X, an optional pane target, optional positive repeat count, and one
     * supported action. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Reject inactive pane modes before executing the selected native copy request. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
