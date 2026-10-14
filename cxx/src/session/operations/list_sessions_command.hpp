#pragma once

#include "commands/command_registry.hpp"
#include "commands/format_target.hpp"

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
    /** @brief Borrow command spellings and every declared query used to capture complete session
     * context. */
    static constexpr commands::CommandDescription description{
        "list-sessions", aliases, operations, commands::ClientContinuation::unchanged,
        commands::CommandOutput::printed};
    /** @brief Accept an optional format expression and reject undeclared options. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Compile before enumeration and format captured session topology without reparsing
     * substituted names. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
