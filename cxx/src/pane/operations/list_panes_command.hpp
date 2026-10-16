#pragma once

#include "commands/command_description.hpp"
#include "commands/format_command_options.hpp"
#include "commands/format_target.hpp"
#include "commands/tmux_format.hpp"

namespace tmux_cxx {
/** @brief List logical panes through their session memberships without dropping hidden zoom panes.
 */
struct ListPanesCommand {
    using Request =
        commands::FormatCommandOptions; ///< Validated scope, target, format, and filter.
    static constexpr std::array<std::string_view, 1> aliases{"lsp"}; ///< Alternate tmux spelling.
    /** @brief Formatting and targeting guarantees for pane enumeration. */
    static constexpr std::array<std::string_view, 6> notes{
        commands::format_command_flags_support, commands::format_target_support,
        commands::format_list_target_support,   commands::format_field_support,
        commands::format_expression_support,    commands::format_expression_bounds_support};
    /** @brief Borrow list-panes spellings and every declared query used to capture its rows. */
    static constexpr commands::CommandDescription description{
        .name = "list-panes",
        .syntax = "list-panes [-as] [-t target] [-F format] [-f filter] [--]",
        .aliases = aliases,
        .operations = commands::format_target_operations,
        .output = commands::CommandOutput::printed,
        .notes = notes};
    /** @brief Accept window, session, or server scope with exact targets, output expressions, and
     * filters. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Enumerate logical pane order for each membership, preserving pane indices before
     * filtering. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
