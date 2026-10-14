#pragma once

#include "commands/command_registry.hpp"
#include "window/operations/next_layout_command.hpp"
#include "window/operations/previous_layout_command.hpp"
#include "window_link/window_target.hpp"
#include <tmux_cxx/window/operations/select_layout.hpp>

#include <array>
#include <variant>

namespace tmux_cxx {
/** @brief Resolve a stock window target before selecting or cycling its shared pane arrangement.
 */
struct SelectLayoutCommand {
    /** @brief Retain an explicit membership target and a validated exact preset name. */
    struct PresetRequest {
        SessionWindowTarget target; ///< Exact session and window index.
        WindowLayoutPreset preset;  ///< Shared-window arrangement selected by its stock name.
    };
    using Request =
        std::variant<PresetRequest, NextLayoutCommand::Request,
                     PreviousLayoutCommand::Request>; ///< One unambiguous layout selection.
    static constexpr std::array<std::string_view, 1> aliases{"selectl"}; ///< Stock tmux alias.
    static constexpr std::array operations{
        ListSessions::description.id, ListWindowLinks::description.id, SelectLayout::description.id,
        NextLayout::description.id,
        PreviousLayout::description.id}; ///< Lookup and every supported layout operation.
    /** @brief Borrow stock spellings and the typed layout dependency for startup validation. */
    static constexpr commands::CommandDescription description{"select-layout", aliases, operations};
    /** @brief Require an explicit membership target and one preset or cycle direction. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Delegate one validated layout choice to its shared typed operation. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
