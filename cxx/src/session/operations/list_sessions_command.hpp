#pragma once

#include "commands/command_description.hpp"
#include "commands/format_target.hpp"
#include "commands/tmux_format.hpp"

#include <array>

namespace tmux_cxx {
/** @brief Translate stock list-sessions into shared observation and command-owned formatting. */
struct ListSessionsCommand {
    /** @brief Stock format expression applied to materialized session values. */
    struct Request {
        std::string expression; ///< Supported stock format expression.
    };
    /** @brief Declared alternate stock spellings for this command. */
    static constexpr std::array<std::string_view, 1> aliases{"ls"};
    static constexpr auto &operations = commands::format_target_operations;
    ///< Actual topology, client, selection, window, layout, and pane observation dependencies.
    static constexpr std::array flags{
        commands::CommandFlag{'F', commands::CommandFlagArgument::required}};
    ///< The last supplied format selects rendering while hook facts retain every occurrence.
    /** @brief Formatting support and default output of session enumeration. */
    static constexpr std::array<std::string_view, 4> notes{
        commands::format_field_support, commands::format_expression_support,
        commands::format_expression_bounds_support,
        "list-sessions retains name-only default output; repeated -F values use the last format; "
        "filters and other flags are unsupported"};
    /** @brief Borrow command spellings and every declared query used to capture complete session
     * context. */
    static constexpr commands::CommandDescription description{
        .name = "list-sessions",
        .syntax = "list-sessions [-F format]",
        .aliases = aliases,
        .operations = operations,
        .output = commands::CommandOutput::printed,
        .notes = notes,
        .after_hook = HookDescription{"after-list-sessions", HookScope::session},
        .arguments = commands::CommandArgumentSyntax{flags, 0, 0}};
    /** @brief Accept an optional format expression and reject undeclared options. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Compile before enumeration and format captured session topology without reparsing
     * substituted names. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
