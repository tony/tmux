#pragma once

#include "commands/command_description.hpp"
#include "window_link/window_target.hpp"
#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/session/operations/read_session_window_selection.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>
#include <tmux_cxx/window_link/operations/select_window.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Translate exact stock window targets into session-owned membership selection. */
struct SelectWindowCommand {
    /** @brief Resolve an exact index within an explicit session or the command's live defaults. */
    struct Request {
        std::optional<std::string> session; ///< Absent for :index and :=index targets.
        std::uint32_t index;                ///< Exact session-owned index.
    };
    static constexpr std::array<std::string_view, 1> aliases{
        "selectw"}; ///< Alternate tmux spelling.
    static constexpr std::array operations{
        SelectWindow::description.id,    ListSessions::description.id,
        ListWindowLinks::description.id, ReadSessionWindowSelection::description.id,
        ListClients::description.id,     ListPanes::description.id};
    ///< Selection and live target queries.
    /** @brief Membership restrictions shared with window selection. */
    static constexpr std::array<std::string_view, 1> notes{
        "select-window supports exact session:index, :index, and :=index targets; window names, "
        "@identities, "
        "relative targets, and navigation flags are unsupported"};
    static constexpr std::array flags{
        commands::CommandFlag{'t', commands::CommandFlagArgument::required}};
    ///< Explicit target flag; repeated values preserve tmux's last-value selection.
    /** @brief Borrow command spellings and the required selection operation. */
    static constexpr commands::CommandDescription description{
        .name = "select-window",
        .syntax = "select-window -t target",
        .aliases = aliases,
        .operations = operations,
        .notes = notes,
        .after_hook = HookDescription{"after-select-window", HookScope::session},
        .arguments = commands::CommandArgumentSyntax{flags, 0, 0}};
    /** @brief Require one exact index, optionally qualified by an explicit session. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Select the live membership and replace command defaults only when the session
     * selection changes.
     */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
