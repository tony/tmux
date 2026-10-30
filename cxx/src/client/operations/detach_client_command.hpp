#pragma once

#include "client/operations/request_client_detach.hpp"
#include "commands/command_description.hpp"

#include <tmux_cxx/client/operations/detach_client.hpp>
#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Resolve stock client detachment through the shared attachment lifecycle. */
struct DetachClientCommand {
    /** @brief Retain session selection and the all-other-clients flag until execution. */
    struct Request {
        std::optional<std::string> session; ///< Exact name or $identity; takes precedence over -a.
        bool other_clients = false;         ///< Keep the default target and detach other clients.
    };
    static constexpr std::array<std::string_view, 1> aliases{"detach"}; ///< Stock short spelling.
    static constexpr std::array actions{RequestClientDetach::description.id};
    ///< Typed departure request completed by the connection's shared client lifecycle.
    static constexpr std::array operations{
        DetachClient::description.id, ListClients::description.id, ListSessions::description.id};
    ///< Shared lifecycle and live selection prerequisites.
    static constexpr std::array flags{
        commands::CommandFlag{'a', commands::CommandFlagArgument::none},
        commands::CommandFlag{'s', commands::CommandFlagArgument::required}};
    ///< Supported stock flags with grouping and last-value semantics.
    static constexpr std::array<std::string_view, 3> notes{
        "detach-client requires an attached default client; it prefers the invoking attachment, "
        "then session and client activity; -a keeps that client; -s selects an exact session "
        "name or $identity and an absent session does nothing",
        "sessions persist; departure retains caller targets through ready command tails, rejects "
        "new input, and cancels unresolved waits; restoration belongs to connection departure; "
        "-t, -P, -E, and read-only attachments remain unsupported",
        "departure waits for a complete command pass with no progress; sustained command traffic "
        "from other clients can postpone the departure handshake"};
    ///< Selection, partial-effect, and compatibility limits.
    static constexpr commands::CommandDescription description{
        .name = "detach-client",
        .syntax = "detach-client [-a] [-s target-session]",
        .aliases = aliases,
        .operations = operations,
        .notes = notes,
        .client_actions = actions,
        .arguments = commands::CommandArgumentSyntax{flags, 0, 0}};
    ///< Entity-owned command registration without transport-specific dispatch.
    /** @brief Retain a nonempty optional session target after shared flag validation. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Request selected departures without changing queued targets or persistent sessions.
     */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
