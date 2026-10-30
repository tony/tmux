#pragma once

#include "commands/command_description.hpp"

#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/key_table/operations/read_key_tables.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Render copied runtime key definitions without selecting or executing their bodies. */
struct ListKeysCommand {
    /** @brief Retain optional exact table selection until inspection executes. */
    struct Request {
        std::optional<std::string> table; ///< Exact table, or every named table.
    };
    static constexpr std::array<std::string_view, 1> aliases{"lsk"}; ///< Stock short spelling.
    static constexpr std::array operations{
        ReadKeyTables::description.id, ListClients::description.id, ListSessions::description.id};
    ///< Copied inspection and client-derived hook target prerequisites.
    static constexpr std::array flags{
        commands::CommandFlag{'T', commands::CommandFlagArgument::required}};
    ///< Only complete table inspection is supported.
    static constexpr std::array<std::string_view, 2> notes{
        "list-keys prints all bindings or one exact table in table-name and normalized-key order "
        "with modern argument escaping and spacing; notes remain available through typed snapshots",
        "all result sizes print to stdout, including singleton tables; stock tmux 3.7 singleton "
        "status delivery, positional key selection, -1, and other listing modifiers are "
        "unsupported"};
    ///< Deterministic stdout adaptation independent of release-sensitive singleton presentation.
    static constexpr commands::CommandDescription description{
        .name = "list-keys",
        .syntax = "list-keys [-T key-table]",
        .aliases = aliases,
        .operations = operations,
        .output = commands::CommandOutput::printed,
        .notes = notes,
        .after_hook = HookDescription{"after-list-keys", HookScope::session},
        .arguments = commands::CommandArgumentSyntax{flags, 0, 0}};
    ///< Shared syntax rejects unsupported listing combinations before execution.
    /** @brief Retain one optional nonempty table name after shared flag parsing. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Copy current named tables and print their canonical retained command definitions. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
