#pragma once

#include "commands/command_description.hpp"
#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/pane/operations/split_pane.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Translate declared stock split-window syntax into the shared SplitPane operation. */
struct SplitWindowCommand {
    using Request = SplitPane::Request; ///< @copybrief SplitPane::Request
    /** @brief Declared alternate stock spelling for this command. */
    static constexpr std::array<std::string_view, 1> aliases{"splitw"};
    static constexpr std::array operations{
        SplitPane::description.id, ListSessions::description.id, ListClients::description.id,
        ListWindowLinks::description.id,
        ListPanes::description.id}; ///< Required split and pre-mutation target observations.
    /** @brief Target and initial zoom guarantees shared with pane splitting. */
    static constexpr std::array<std::string_view, 1> notes{
        "split-window -Z zooms its resulting pane; an exact percent-prefixed pane target is "
        "required; implicit targets and other flags are unsupported"};
    /** @brief Borrowed spellings and the required pane operation identity. */
    static constexpr commands::CommandDescription description{
        .name = "split-window",
        .syntax = "split-window [-h|-v] [-Z] -t %pane [command]",
        .aliases = aliases,
        .operations = operations,
        .notes = notes};
    /** @brief Require an exact pane target, optional orientation and zoom, and one optional
     * command.
     */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Split through native behavior and retain the new pane as this command's default.
     * @details Successful ambiguous membership clears the default without rejecting the split.
     */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
