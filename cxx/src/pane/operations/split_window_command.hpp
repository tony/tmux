#pragma once

#include "commands/command_description.hpp"
#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/pane/operations/split_pane.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <array>
#include <optional>
#include <string>

namespace tmux_cxx {
/** @brief Translate declared stock split-window syntax into the shared SplitPane operation. */
struct SplitWindowCommand {
    /** @brief Retain split arguments while resolving an omitted pane at execution. */
    struct Request {
        std::optional<PaneId> pane;       ///< Exact pane identity, or the live command default.
        PaneSplitOrientation orientation; ///< Direction dividing the target's layout cell.
        std::string command;              ///< Shell command for the new pane's program.
        bool zoom_new_pane;               ///< Display the resulting pane fullscreen when requested.
    };
    /** @brief Declared alternate stock spelling for this command. */
    static constexpr std::array<std::string_view, 1> aliases{"splitw"};
    static constexpr std::array operations{
        SplitPane::description.id, ListSessions::description.id, ListClients::description.id,
        ListWindowLinks::description.id,
        ListPanes::description.id}; ///< Required split and pre-mutation target observations.
    /** @brief Target and initial zoom guarantees shared with pane splitting. */
    static constexpr std::array<std::string_view, 2> notes{
        "split-window -Z zooms its resulting pane; explicit targets require exact percent-prefixed "
        "pane identities; other flags are unsupported",
        "omitted pane targets use live queued context, client attachment, then session activity"};
    /** @brief Borrowed spellings and the required pane operation identity. */
    static constexpr commands::CommandDescription description{
        .name = "split-window",
        .syntax = "split-window [-h|-v] [-Z] [-t %pane] [command]",
        .aliases = aliases,
        .operations = operations,
        .notes = notes};
    /** @brief Parse an optional exact pane target, orientation, zoom, and one shell command. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Split through native behavior and retain the new pane as this command's default.
     * @details Successful ambiguous membership clears the default without rejecting the split.
     */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
