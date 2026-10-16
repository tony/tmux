#pragma once

#include "commands/command_description.hpp"
#include "commands/format_command_options.hpp"
#include "commands/format_target.hpp"
#include "commands/tmux_format.hpp"

namespace tmux_cxx {
/** @brief Print a targeted tmux message or discover available fields without inventing client
 * status rendering. */
struct DisplayMessageCommand {
    using Request = commands::FormatCommandOptions; ///< Validated print, literal, discovery, and
                                                    ///< target options.
    static constexpr std::array<std::string_view, 1> aliases{
        "display"}; ///< Alternate tmux spelling.
    /** @brief Printing support borrowed from shared format and target readers. */
    static constexpr std::array<std::string_view, 6> notes{
        commands::format_command_flags_support,
        commands::format_target_support,
        commands::format_field_support,
        commands::format_expression_support,
        commands::format_expression_bounds_support,
        "display-message requires -p or -a; -F and a message conflict; nonprinting status messages "
        "are unsupported; missing targets expand empty entity context"};
    /** @brief Borrow display-message spellings and every declared query used to capture its
     * context. */
    static constexpr commands::CommandDescription description{
        .name = "display-message",
        .syntax = "display-message [-alp] [-t target] [-F format] [--] [message]",
        .aliases = aliases,
        .operations = commands::format_target_operations,
        .output = commands::CommandOutput::printed,
        .notes = notes};
    /** @brief Require printing or discovery, rejecting unsupported status messages and conflicting
     * format arguments. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Print compiled or literal text, or sorted available fields, with optional
     * stale-target context. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
