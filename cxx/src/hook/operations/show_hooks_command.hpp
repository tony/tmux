#pragma once

#include "commands/command_description.hpp"
#include "hook/hook_command_arguments.hpp"

#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/hook/operations/read_hooks.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Inspect local hook assignments through copied definitions without resolving inheritance.
 */
struct ShowHooksCommand {
    /** @brief Select an owner and optional declaration or array member at execution time. */
    struct Request {
        HookCommandTarget target; ///< Explicit scope and unresolved target.
        std::optional<HookCommandName>
            hook; ///< Absent selection lists the owner's supported hooks.
    };
    static constexpr std::array flags{
        commands::CommandFlag{'g', commands::CommandFlagArgument::none},
        commands::CommandFlag{'w', commands::CommandFlagArgument::none},
        commands::CommandFlag{'p', commands::CommandFlagArgument::none},
        commands::CommandFlag{'t', commands::CommandFlagArgument::required}};
    ///< Inspection scope and target use the same parser as hook assignments.
    static constexpr std::array operations{
        ReadHooks::description.id, ListClients::description.id, ListSessions::description.id,
        ListWindowLinks::description.id, ListPanes::description.id};
    ///< Native inspection and target prerequisites validated before command publication.
    static constexpr std::array<std::string_view, 2> notes{
        "show-hooks prints local assignments in name and numeric index order; absent local "
        "overrides print nothing, while global supported declarations have empty defaults",
        "inspection uses canonical command names and tmux 3.7 argument escaping; entered argument "
        "order is retained instead of normalizing command flags"};
    ///< Assignment visibility and inspection fidelity.
    static constexpr commands::CommandDescription description{
        .name = "show-hooks",
        .syntax = "show-hooks [-gpw] [-t target] [hook[index]]",
        .aliases = {},
        .operations = operations,
        .output = commands::CommandOutput::printed,
        .notes = notes,
        .arguments = commands::CommandArgumentSyntax{flags, 0, 1}};
    ///< Supported inspection grammar and printed-output contract.
    /** @brief Parse inspection scope and an optional bounded hook member without touching state. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Print copied local definitions while preserving empty arrays and indexed empty
     * bodies. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
