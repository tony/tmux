#pragma once

#include "commands/command_description.hpp"

#include <tmux_cxx/session/operations/kill_session.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Resolve stock session deletion before invoking the existing typed lifecycle operation. */
struct KillSessionCommand {
    /** @brief Retain target text until command execution resolves the session to remove. */
    struct Request {
        std::string target; ///< Exact session name or dollar-prefixed identity.
    };
    static constexpr std::array<std::string_view, 0> aliases{}; ///< Stock deletion has no alias.
    static constexpr std::array operations{ListSessions::description.id,
                                           KillSession::description.id}; ///< Lookup and deletion.
    /** @brief Target restrictions of session destruction. */
    static constexpr std::array<std::string_view, 1> notes{
        "kill-session requires an exact session name or $identity; implicit targets, -a/-C/-g "
        "flags, and extra operands are unsupported"};
    static constexpr commands::CommandDescription description{
        .name = "kill-session",
        .syntax = "kill-session -t target",
        .aliases = aliases,
        .operations = operations,
        .notes = notes}; ///< Frozen spelling and native dependencies.
    /** @brief Require one explicit nonempty target before any deletion effects. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Reuse native detachment and membership removal without promising rollback of prior
     * effects. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
