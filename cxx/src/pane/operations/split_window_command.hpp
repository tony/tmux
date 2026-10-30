#pragma once

#include "commands/command_description.hpp"
#include "pane/pane_target.hpp"
#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/pane/operations/split_pane.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/session/operations/read_session_window_selection.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <array>
#include <optional>
#include <string>

namespace tmux_cxx {
/** @brief Translate declared stock split-window syntax into the shared SplitPane operation. */
struct SplitWindowCommand {
    /** @brief Retain split arguments and pane selection until command execution. */
    struct Request {
        std::optional<PaneTarget> target; ///< Exact identity, active-pane offset, or live default.
        PaneSplitOrientation orientation; ///< Direction dividing the target's layout cell.
        std::string command;              ///< Shell command for the new pane's program.
        bool zoom_new_pane;               ///< Display the resulting pane fullscreen when requested.
    };
    /** @brief Declared alternate stock spelling for this command. */
    static constexpr std::array<std::string_view, 1> aliases{"splitw"};
    static constexpr std::array operations{
        SplitPane::description.id,
        ListSessions::description.id,
        ListClients::description.id,
        ListWindowLinks::description.id,
        ReadSessionWindowSelection::description.id,
        ListPanes::description.id}; ///< Required split and pre-mutation target observations.
    /** @brief Target and initial zoom guarantees shared with pane splitting. */
    static constexpr std::array<std::string_view, 3> notes{
        "split-window -Z zooms its resulting pane; repeated flags retain their values and the "
        "last target selects execution; conflicting orientations and other flags are unsupported",
        pane_target_support, pane_command_target_support};
    static constexpr std::array flags{
        commands::CommandFlag{'h', commands::CommandFlagArgument::none},
        commands::CommandFlag{'v', commands::CommandFlagArgument::none},
        commands::CommandFlag{'Z', commands::CommandFlagArgument::none},
        commands::CommandFlag{'t', commands::CommandFlagArgument::required}};
    ///< Split orientation, initial zoom, and targets retained for hook formats.
    /** @brief Borrowed spellings and the required pane operation identity. */
    static constexpr commands::CommandDescription description{
        .name = "split-window",
        .syntax = "split-window [-h|-v] [-Z] [-t target-pane] [command]",
        .aliases = aliases,
        .operations = operations,
        .notes = notes,
        .after_hook = HookDescription{"after-split-window", HookScope::session},
        .arguments = commands::CommandArgumentSyntax{flags, 0, 1}};
    /** @brief Parse an optional pane target, orientation, zoom, and one shell command. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Split through native behavior and retain the new pane for caller defaults and its
     * hook. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
