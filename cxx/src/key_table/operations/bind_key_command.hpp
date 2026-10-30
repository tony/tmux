#pragma once

#include "commands/command_description.hpp"

#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/key_table/key_code.hpp>
#include <tmux_cxx/key_table/operations/bind_key.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Replace one runtime key binding after validating its complete command body. */
struct BindKeyCommand {
    /** @brief Retain a normalized key, table, note, and textual or packed command body. */
    struct Request {
        std::string table;      ///< Explicit table, root for -n, or the default prefix table.
        key_table::KeyCode key; ///< Shared normalized identity validated before command admission.
        std::optional<std::string> note; ///< Optional description replaced with the complete body.
        std::vector<std::string> body;   ///< One textual body or a packed command argument vector.
    };
    static constexpr std::array<std::string_view, 1> aliases{"bind"}; ///< Stock short spelling.
    static constexpr std::array operations{BindKey::description.id, ListClients::description.id,
                                           ListSessions::description.id};
    ///< Shared binding publication and client-derived hook target prerequisites.
    static constexpr std::array flags{
        commands::CommandFlag{'n', commands::CommandFlagArgument::none},
        commands::CommandFlag{'N', commands::CommandFlagArgument::required},
        commands::CommandFlag{'T', commands::CommandFlagArgument::required}};
    ///< Explicit table selection takes precedence over the root-table flag.
    static constexpr std::array<std::string_view, 2> notes{
        "bind-key requires a complete registered command body; failed parsing or storage admission "
        "preserves the previous binding; -T takes precedence over -n",
        "repeat timers, Any, mouse keys, and note-only updates are unsupported; optional -N notes "
        "accompany complete replacements; removed defaults are never restored"};
    ///< Supported grammar and effect-free failed replacement policy.
    static constexpr commands::CommandDescription description{
        .name = "bind-key",
        .syntax = "bind-key [-n] [-T key-table] [-N note] key command [argument ...]",
        .aliases = aliases,
        .operations = operations,
        .notes = notes,
        .after_hook = HookDescription{"after-bind-key", HookScope::session},
        .arguments =
            commands::CommandArgumentSyntax{flags, 2, commands::command_group_argument_limit}};
    ///< Shared argument parsing retains all body arguments before execution.
    /** @brief Normalize the key while retaining the complete body and optional note. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Parse every body command before publishing through shared runtime table storage. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
