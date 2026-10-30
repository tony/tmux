#pragma once

#include "commands/command_description.hpp"
#include "pane/copy_mode.hpp"
#include "pane/pane_target.hpp"

#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/pane/operations/enter_copy_mode.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/session/operations/read_session_window_selection.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <array>
#include <optional>

namespace tmux_cxx {
/** @brief Resolve stock copy-mode entry into the shared pane operation. */
struct CopyModeCommand {
    /** @brief Retain optional pane selection until the entry command executes. */
    struct Request {
        std::optional<PaneTarget> target; ///< Exact identity, active-pane offset, or live default.
    };
    static constexpr std::array<std::string_view, 0> aliases{}; ///< No alternate stock spelling.
    static constexpr std::array operations{
        EnterCopyMode::description.id, ListClients::description.id,
        ListSessions::description.id,  ListWindowLinks::description.id,
        ListPanes::description.id,     ReadSessionWindowSelection::description.id};
    ///< Shared mode entry and complete target query dependencies.
    /** @brief Capture and selection guarantees exposed by copy-mode entry. */
    static constexpr std::array<std::string_view, 5> notes{
        copy_mode_capture_support, copy_mode_selection_support, copy_mode_reflow_support,
        pane_target_support, pane_command_target_support};
    static constexpr std::array flags{
        commands::CommandFlag{'t', commands::CommandFlagArgument::required}};
    ///< Repeated targets retain all values for hooks and resolve only the last.
    static constexpr commands::CommandDescription description{
        .name = "copy-mode",
        .syntax = "copy-mode [-t target-pane]",
        .aliases = aliases,
        .operations = operations,
        .notes = notes,
        .after_hook = HookDescription{"after-copy-mode", HookScope::session},
        .arguments = commands::CommandArgumentSyntax{flags, 0, 0}};
    ///< Stock spelling and shared operation dependency.
    /** @brief Accept an optional pane target before entry effects. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Enter shared pane mode and return no command-stream output. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
