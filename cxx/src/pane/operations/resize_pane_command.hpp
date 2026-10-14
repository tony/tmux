#pragma once

#include "commands/command_registry.hpp"
#include <tmux_cxx/pane/operations/resize_pane.hpp>
#include <tmux_cxx/pane/operations/resize_pane_to.hpp>

#include <array>
#include <variant>

namespace tmux_cxx {
/** @brief Adapt stock relative border movement or absolute pane dimensions to shared operations. */
struct ResizePaneCommand {
    using Request = std::variant<ResizePane::Request,
                                 ResizePaneTo::Request>; ///< One validated resize interpretation.
    static constexpr std::array<std::string_view, 1> aliases{"resizep"}; ///< Stock alias.
    static constexpr std::array operations{
        ResizePane::description.id,
        ResizePaneTo::description.id}; ///< Both supported resize operations are required.
    static constexpr commands::CommandDescription description{
        "resize-pane", aliases, operations}; ///< Stock spellings and required operation.
    /** @brief Require an exact pane target and either one direction or positive absolute sizes. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Invoke the shared pane operation and return a completed command. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
