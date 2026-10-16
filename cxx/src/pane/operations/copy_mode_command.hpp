#pragma once

#include "commands/command_description.hpp"
#include "pane/copy_mode.hpp"

#include <tmux_cxx/pane/operations/enter_copy_mode.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Translate explicit stock copy-mode entry into the shared pane operation. */
struct CopyModeCommand {
    using Request =
        EnterCopyMode::Request; ///< Owned pane target without a separate key-style override.
    static constexpr std::array<std::string_view, 0> aliases{}; ///< No alternate stock spelling.
    static constexpr std::array operations{EnterCopyMode::description.id};
    ///< Required native entry operation.
    /** @brief Capture and selection guarantees exposed by copy-mode entry. */
    static constexpr std::array<std::string_view, 4> notes{
        copy_mode_capture_support, copy_mode_selection_support, copy_mode_reflow_support,
        "copy-mode requires an exact percent-prefixed pane target; other flags are unsupported"};
    static constexpr commands::CommandDescription description{.name = "copy-mode",
                                                              .syntax = "copy-mode -t %pane",
                                                              .aliases = aliases,
                                                              .operations = operations,
                                                              .notes = notes};
    ///< Stock spelling and shared operation dependency.
    /** @brief Require exactly one explicit percent-prefixed pane target before entry effects. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Enter shared pane mode and return no command-stream output. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
