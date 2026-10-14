#pragma once

#include "commands/command_registry.hpp"
#include "commands/format_command_options.hpp"
#include "commands/format_target.hpp"

namespace tmux_cxx {
/** @brief List session memberships with tmux formats while retaining shared window ownership. */
struct ListWindowsCommand {
    using Request =
        commands::FormatCommandOptions; ///< Validated flags retained until live observation.
    static constexpr std::array<std::string_view, 1> aliases{"lsw"}; ///< Alternate tmux spelling.
    /** @brief Borrow list-windows spellings and every declared query used to capture its rows. */
    static constexpr commands::CommandDescription description{
        "list-windows", aliases, commands::format_target_operations,
        commands::ClientContinuation::unchanged, commands::CommandOutput::printed};
    /** @brief Accept server scope, exact targeting, custom output, and filtering before observing
     * state. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Enumerate indexed memberships and expand one compiled format against each captured
     * row. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
