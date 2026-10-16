#pragma once

#include "commands/command_description.hpp"
#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/pane/operations/select_pane.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Translate declared stock select-pane syntax into the shared SelectPane operation. */
struct SelectPaneCommand {
    using Request = SelectPane::Request; ///< @copybrief SelectPane::Request
    /** @brief Declared alternate stock spelling for this command. */
    static constexpr std::array<std::string_view, 1> aliases{"selectp"};
    static constexpr std::array operations{
        SelectPane::description.id, ListSessions::description.id, ListClients::description.id,
        ListWindowLinks::description.id,
        ListPanes::description.id}; ///< Required selection and pre-mutation target observations.
    /** @brief Target and zoom guarantees shared with pane selection. */
    static constexpr std::array<std::string_view, 1> notes{
        "select-pane -Z preserves existing zoom while selecting an exact percent-prefixed pane; "
        "implicit targets and other flags are unsupported"};
    /** @brief Borrowed spellings and the required pane operation identity. */
    static constexpr commands::CommandDescription description{.name = "select-pane",
                                                              .syntax = "select-pane [-Z] -t %pane",
                                                              .aliases = aliases,
                                                              .operations = operations,
                                                              .notes = notes};
    /** @brief Require one exact pane target and optionally preserve existing zoom with -Z. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Select a changed pane and replace its command default when membership is resolved.
     * @details Already-active selection preserves current; changed ambiguous membership clears it.
     */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
