#pragma once

#include "commands/command_registry.hpp"
#include "window_link/window_target.hpp"
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/session/operations/read_session_window_selection.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>
#include <tmux_cxx/window_link/operations/select_window.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Translate exact stock window targets into session-owned membership selection. */
struct SelectWindowCommand {
    using Request = SessionWindowTarget; ///< Target retained until execution-time resolution.
    static constexpr std::array<std::string_view, 1> aliases{
        "selectw"}; ///< Alternate tmux spelling.
    static constexpr std::array operations{
        SelectWindow::description.id, ListSessions::description.id, ListWindowLinks::description.id,
        ReadSessionWindowSelection::description.id};
    ///< Selection and live target queries.
    /** @brief Membership restrictions shared with window selection. */
    static constexpr std::array<std::string_view, 1> notes{
        "select-window supports only exact session:index targets; window names, @identities, "
        "relative targets, and navigation flags are unsupported"};
    /** @brief Borrow command spellings and the required selection operation. */
    static constexpr commands::CommandDescription description{.name = "select-window",
                                                              .syntax =
                                                                  "select-window -t session:index",
                                                              .aliases = aliases,
                                                              .operations = operations,
                                                              .notes = notes};
    /** @brief Accept only an explicit -t session:index selection target. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Select the live membership and replace command defaults only when the session
     * selection changes.
     */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
