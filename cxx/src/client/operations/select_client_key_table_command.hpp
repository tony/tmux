#pragma once

#include "commands/command_description.hpp"

#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/client/operations/select_client_key_table.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Select an attached client's runtime key table independently of queued pane targets. */
struct SelectClientKeyTableCommand {
    /** @brief Retain exact table selection and an optional attached terminal path. */
    struct Request {
        std::string table;                 ///< Existing named table selected at execution.
        std::optional<std::string> client; ///< Exact terminal path, or attached-client fallback.
    };
    static constexpr std::array<std::string_view, 1> aliases{"switchc"}; ///< Stock short spelling.
    static constexpr std::array operations{SelectClientKeyTable::description.id,
                                           ListClients::description.id,
                                           ListSessions::description.id};
    ///< Shared table selection and attached-client resolution prerequisites.
    static constexpr std::array flags{
        commands::CommandFlag{'c', commands::CommandFlagArgument::required},
        commands::CommandFlag{'T', commands::CommandFlagArgument::required}};
    ///< Session switching and additional switch-client flags remain unsupported.
    static constexpr std::array<std::string_view, 2> notes{
        "switch-client requires -T and an existing table; it selects the invoking attachment, "
        "then session and client activity, independently of the queued pane target",
        "-c accepts an exact attached ordinary terminal path, its /dev/ abbreviation, and an "
        "optional trailing colon; named control-client targets, session switching, and read-only "
        "attachments remain unsupported"};
    ///< Explicit client lookup never falls back when the requested terminal is absent.
    static constexpr commands::CommandDescription description{
        .name = "switch-client",
        .syntax = "switch-client [-c target-client] -T key-table",
        .aliases = aliases,
        .operations = operations,
        .notes = notes,
        .arguments = commands::CommandArgumentSyntax{flags, 0, 0}};
    ///< Key-table selection leaves attachment and queued entity targets unchanged.
    /** @brief Require a nonempty table and reject an explicitly empty client target. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Resolve exactly one attached client before applying shared key-table selection. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
