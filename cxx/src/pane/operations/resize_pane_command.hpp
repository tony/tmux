#pragma once

#include "commands/command_description.hpp"
#include <tmux_cxx/pane/operations/resize_pane.hpp>
#include <tmux_cxx/pane/operations/resize_pane_to.hpp>
#include <tmux_cxx/pane/operations/toggle_pane_zoom.hpp>

#include <array>
#include <variant>

namespace tmux_cxx {
/** @brief Adapt stock pane resizing or zoom toggling to shared typed operations. */
struct ResizePaneCommand {
    using Request = std::variant<ResizePane::Request, ResizePaneTo::Request,
                                 TogglePaneZoom::Request>; ///< One validated pane adjustment.
    static constexpr std::array<std::string_view, 1> aliases{"resizep"}; ///< Stock alias.
    static constexpr std::array operations{
        ResizePane::description.id, ResizePaneTo::description.id,
        TogglePaneZoom::description.id}; ///< All supported pane adjustments are required.
    /** @brief Supported resize forms and numeric bounds owned by pane layout operations. */
    static constexpr std::array<std::string_view, 1> notes{
        "resize-pane requires exact -t %pane and an isolated zoom toggle, one direction with "
        "optional count, or absolute dimensions in 1..2147483647; zero, percentages, mixed forms, "
        "duplicate flags, mouse resizing, and implicit targets are unsupported"};
    static constexpr commands::CommandDescription description{
        .name = "resize-pane",
        .syntax =
            "resize-pane -t %pane (-L|-R|-U|-D [cells] | -x columns [-y rows] | -y rows | -Z)",
        .aliases = aliases,
        .operations = operations,
        .notes = notes}; ///< Stock spellings and required operation.
    /** @brief Require an exact pane target and one resize form or an isolated zoom toggle. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Invoke the shared pane operation and return a completed command. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
