#pragma once

#include "commands/command_description.hpp"

#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/key_table/operations/remove_key_table.hpp>
#include <tmux_cxx/key_table/operations/unbind_key.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Remove one binding or one whole named table without restoring startup defaults. */
struct UnbindKeyCommand {
    /** @brief Retain validated removal syntax independently of live table existence. */
    struct Request {
        std::string table; ///< Explicit table, root for -n, or the default prefix table.
        std::optional<std::string> key; ///< Canonical key, absent for whole-table removal.
        bool explicit_table;            ///< Missing explicit tables reject individual removal.
    };
    static constexpr std::array<std::string_view, 1> aliases{"unbind"}; ///< Stock short spelling.
    static constexpr std::array operations{
        UnbindKey::description.id, RemoveKeyTable::description.id, ListClients::description.id,
        ListSessions::description.id};
    ///< Shared removal and client-derived hook target prerequisites.
    static constexpr std::array flags{
        commands::CommandFlag{'a', commands::CommandFlagArgument::none},
        commands::CommandFlag{'n', commands::CommandFlagArgument::none},
        commands::CommandFlag{'T', commands::CommandFlagArgument::required}};
    ///< Explicit table selection takes precedence over the root-table flag.
    static constexpr std::array<std::string_view, 2> notes{
        "unbind-key removes one binding; -a removes its entire named table and accepts no key; "
        "-T takes precedence over -n; removed defaults are never restored",
        "missing explicit tables and missing whole tables fail; absent default-table bindings "
        "succeed without effects; quiet -q, Any, and mouse keys are unsupported"};
    ///< Missing-name policy remains separate from native boolean removal results.
    static constexpr commands::CommandDescription description{
        .name = "unbind-key",
        .syntax = "unbind-key [-an] [-T key-table] [key]",
        .aliases = aliases,
        .operations = operations,
        .notes = notes,
        .after_hook = HookDescription{"after-unbind-key", HookScope::session},
        .arguments = commands::CommandArgumentSyntax{flags, 0, 1}};
    ///< Shared syntax rejects unsupported modifiers before command effects.
    /** @brief Reject missing keys and whole-table/key combinations before retaining removal. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Apply stock missing-table policy before executing shared removal operations. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
