#pragma once

#include "commands/command_registry.hpp"
#include "commands/format_command_options.hpp"
#include "commands/format_target.hpp"

namespace tmux_cxx {
/** @brief List logical panes through their session memberships without dropping hidden zoom panes.
 */
struct ListPanesCommand {
    using Request =
        commands::FormatCommandOptions; ///< Validated scope, target, format, and filter.
    static constexpr std::array<std::string_view, 1> aliases{"lsp"}; ///< Alternate tmux spelling.
    /** @brief Borrow list-panes spellings and every declared query used to capture its rows. */
    static constexpr commands::CommandDescription description{
        "list-panes", aliases, commands::format_target_operations,
        commands::ClientContinuation::unchanged, commands::CommandOutput::printed};
    /** @brief Accept window, session, or server scope with exact targets, output expressions, and
     * filters. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Enumerate logical pane order for each membership, preserving pane indices before
     * filtering. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
