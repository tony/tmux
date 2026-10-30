#pragma once

#include "commands/command_description.hpp"
#include "commands/format_command_options.hpp"
#include "commands/format_target.hpp"
#include "commands/tmux_format.hpp"

namespace tmux_cxx {
/** @brief List session memberships with tmux formats while retaining shared window ownership. */
struct ListWindowsCommand {
    using Request =
        commands::FormatCommandOptions; ///< Validated flags retained until live observation.
    static constexpr std::array<std::string_view, 1> aliases{"lsw"}; ///< Alternate tmux spelling.
    static constexpr std::array flags{
        commands::CommandFlag{'a', commands::CommandFlagArgument::none},
        commands::CommandFlag{'t', commands::CommandFlagArgument::required},
        commands::CommandFlag{'F', commands::CommandFlagArgument::required},
        commands::CommandFlag{'f', commands::CommandFlagArgument::required}};
    ///< Scope, target, output, and filtering share stock flag parsing.
    /** @brief Formatting and targeting guarantees for membership enumeration. */
    static constexpr std::array<std::string_view, 6> notes{
        commands::format_command_flags_support, commands::format_target_support,
        commands::format_list_target_support,   commands::format_field_support,
        commands::format_expression_support,    commands::format_expression_bounds_support};
    /** @brief Borrow list-windows spellings and every declared query used to capture its rows. */
    static constexpr commands::CommandDescription description{
        .name = "list-windows",
        .syntax = "list-windows [-a] [-t target] [-F format] [-f filter] [--]",
        .aliases = aliases,
        .operations = commands::format_target_operations,
        .output = commands::CommandOutput::printed,
        .notes = notes,
        .after_hook = HookDescription{"after-list-windows", HookScope::session},
        .arguments = commands::CommandArgumentSyntax{flags, 0, 0}};
    /** @brief Retain the final target, format, and filter after shared flag parsing. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Enumerate indexed memberships and expand one compiled format against each captured
     * row. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
