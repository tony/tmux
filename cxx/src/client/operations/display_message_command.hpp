#pragma once

#include "commands/command_registry.hpp"
#include "commands/format_command_options.hpp"
#include "commands/format_target.hpp"

namespace tmux_cxx {
/** @brief Print a targeted tmux message or discover available fields without inventing client
 * status rendering. */
struct DisplayMessageCommand {
    using Request = commands::FormatCommandOptions; ///< Validated print, literal, discovery, and
                                                    ///< target options.
    static constexpr std::array<std::string_view, 1> aliases{
        "display"}; ///< Alternate tmux spelling.
    /** @brief Borrow display-message spellings and every declared query used to capture its
     * context. */
    static constexpr commands::CommandDescription description{
        "display-message", aliases, commands::format_target_operations,
        commands::ClientContinuation::unchanged, commands::CommandOutput::printed};
    /** @brief Require printing or discovery, rejecting unsupported status messages and conflicting
     * format arguments. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Print compiled or literal text, or sorted available fields, with optional
     * stale-target context. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
