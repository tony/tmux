#pragma once

#include "commands/command_description.hpp"
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>
#include <tmux_cxx/window_link/operations/next_window.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Resolve an explicit stock session target before next window selection. */
struct NextWindowCommand {
    /** @brief Retain the session target until execution against current state. */
    struct Request {
        std::string session; ///< Exact session name or dollar-prefixed identity.
    };
    static constexpr std::array<std::string_view, 1> aliases{"next"}; ///< Stock tmux alias.
    static constexpr std::array operations{NextWindow::description.id, ListSessions::description.id,
                                           ListWindowLinks::description.id};
    ///< Navigation and live membership queries.
    /** @brief Target and navigation restrictions for forward window selection. */
    static constexpr std::array<std::string_view, 1> notes{
        "next-window requires an exact session target; alerts, last-window, implicit targets, and "
        "other navigation flags are unsupported"};
    static constexpr std::array flags{
        commands::CommandFlag{'t', commands::CommandFlagArgument::required}};
    ///< Explicit target flag; repeated values preserve tmux's last-value selection.
    /** @brief Borrow command spellings and the typed navigation dependency. */
    static constexpr commands::CommandDescription description{
        .name = "next-window",
        .syntax = "next-window -t session",
        .aliases = aliases,
        .operations = operations,
        .notes = notes,
        .after_hook = HookDescription{"after-select-window", HookScope::session},
        .arguments = commands::CommandArgumentSyntax{flags, 0, 0}};
    /** @brief Require one explicit session target and reject unsupported navigation flags. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Navigate the live session and carry its resulting membership into subsequent
     * commands. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
