#pragma once

#include "commands/command_description.hpp"

#include <tmux_cxx/session/operations/list_sessions.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Observe one exact stock session target through the shared session catalog. */
struct HasSessionCommand {
    /** @brief Retain target text until command execution resolves current session state. */
    struct Request {
        std::string target; ///< Exact session name or dollar-prefixed identity.
    };
    static constexpr std::array<std::string_view, 1> aliases{"has"};      ///< Stock query alias.
    static constexpr std::array operations{ListSessions::description.id}; ///< Target lookup.
    /** @brief Target restrictions of the session existence query. */
    static constexpr std::array<std::string_view, 1> notes{
        "has-session requires an exact session name or $identity; implicit targets, -a/-C/-g "
        "flags, and extra operands are unsupported"};
    static constexpr commands::CommandDescription description{
        .name = "has-session",
        .syntax = "has-session -t target",
        .aliases = aliases,
        .operations = operations,
        .notes = notes}; ///< Frozen spellings and native dependency.
    /** @brief Require one explicit nonempty target and reject undeclared arguments. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Return empty successful output only when the target currently exists. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
