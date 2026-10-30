#pragma once

#include "commands/command_description.hpp"
#include "pane/pane_target.hpp"
#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/pane/operations/select_pane.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/session/operations/read_session_window_selection.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <array>
#include <optional>

namespace tmux_cxx {
/** @brief Translate declared stock select-pane syntax into the shared SelectPane operation. */
struct SelectPaneCommand {
    /** @brief Resolve optional pane selection only when its command executes. */
    struct Request {
        std::optional<PaneTarget> target; ///< Exact identity, active-pane offset, or live default.
        bool preserve_zoom;               ///< Preserve existing zoom when changing active panes.
    };
    /** @brief Declared alternate stock spelling for this command. */
    static constexpr std::array<std::string_view, 1> aliases{"selectp"};
    static constexpr std::array operations{
        SelectPane::description.id,
        ListSessions::description.id,
        ListClients::description.id,
        ListWindowLinks::description.id,
        ReadSessionWindowSelection::description.id,
        ListPanes::description.id}; ///< Required selection and pre-mutation target observations.
    /** @brief Target and zoom guarantees shared with pane selection. */
    static constexpr std::array<std::string_view, 3> notes{
        "select-pane -Z preserves existing zoom; repeated flags retain their values and the last "
        "target selects execution; other flags are unsupported",
        pane_target_support, pane_command_target_support};
    static constexpr std::array flags{
        commands::CommandFlag{'Z', commands::CommandFlagArgument::none},
        commands::CommandFlag{'t', commands::CommandFlagArgument::required}};
    ///< Zoom preservation and target values retained for hook formats.
    /** @brief Borrowed spellings and the required pane operation identity. */
    static constexpr commands::CommandDescription description{
        .name = "select-pane",
        .syntax = "select-pane [-Z] [-t target-pane]",
        .aliases = aliases,
        .operations = operations,
        .notes = notes,
        .after_hook = HookDescription{"after-select-pane", HookScope::session},
        .arguments = commands::CommandArgumentSyntax{flags, 0, 0}};
    /** @brief Parse an optional pane target and zoom preservation flag. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Select a changed pane, replacing caller defaults and retaining its hook target.
     * @details Already-active selection preserves caller context and inserts no hook. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
