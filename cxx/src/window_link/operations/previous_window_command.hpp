#pragma once

#include "commands/command_description.hpp"
#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>
#include <tmux_cxx/window_link/operations/previous_window.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Resolve a stock session target or live defaults before previous window selection. */
struct PreviousWindowCommand {
    /** @brief Retain the session target until execution against current state. */
    struct Request {
        std::optional<std::string>
            session; ///< Exact session name or identity; absent uses command defaults.
    };
    static constexpr std::array<std::string_view, 1> aliases{"prev"}; ///< Stock tmux alias.
    static constexpr std::array operations{
        PreviousWindow::description.id, ListSessions::description.id,
        ListWindowLinks::description.id, ListClients::description.id, ListPanes::description.id};
    ///< Navigation and live membership queries.
    /** @brief Target and navigation restrictions for backward window selection. */
    static constexpr std::array<std::string_view, 1> notes{
        "previous-window omitted targets use queued context, client attachment, then session "
        "activity; "
        "alerts, last-window, and other navigation flags are unsupported"};
    static constexpr std::array flags{
        commands::CommandFlag{'t', commands::CommandFlagArgument::required}};
    ///< Explicit target flag; repeated values preserve tmux's last-value selection.
    /** @brief Borrow command spellings and the typed navigation dependency. */
    static constexpr commands::CommandDescription description{
        .name = "previous-window",
        .syntax = "previous-window [-t session]",
        .aliases = aliases,
        .operations = operations,
        .notes = notes,
        .after_hook = HookDescription{"after-select-window", HookScope::session},
        .arguments = commands::CommandArgumentSyntax{flags, 0, 0}};
    /** @brief Retain an optional exact session target and reject unsupported navigation flags. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @copybrief tmux_cxx::NextWindowCommand::execute */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
