#pragma once

#include "commands/command_description.hpp"
#include "window/window_name.hpp"
#include "window_link/window_target.hpp"
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/window/operations/create_window.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>
#include <tmux_cxx/window_link/operations/select_window.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Compose window creation and optional selection for the declared new-window syntax. */
struct NewWindowCommand {
    /** @brief Retain creation arguments while resolving the session and index only at execution. */
    struct Request {
        std::optional<SessionWindowTarget> target; ///< Explicit destination, or queued defaults.
        std::optional<std::string> name;           ///< Explicit name, or an initial program name.
        std::string command = "/bin/sh";           ///< First pane's shell command.
        bool detached = false; ///< Preserve current selection when the -d flag was supplied.
    };
    static constexpr std::array<std::string_view, 1> aliases{"neww"}; ///< Alternate tmux spelling.
    static constexpr std::array operations{
        CreateWindow::description.id, SelectWindow::description.id, ListSessions::description.id,
        ListWindowLinks::description.id};
    ///< Creation, selection, and target queries.
    /** @brief Creation defaults shared with native window operations. */
    static constexpr std::array<std::string_view, 3> notes{
        window_name_support, window_initial_name_support,
        "new-window omitted targets use queued context, client attachment, then session activity; "
        "omitted indices use the first free slot from zero; formats and other flags are "
        "unsupported"};
    /** @brief Borrow command spellings and every operation used by its execution. */
    static constexpr commands::CommandDescription description{
        .name = "new-window",
        .syntax = "new-window [-d] [-t session[:index]] [-n name] [--] [command]",
        .aliases = aliases,
        .operations = operations,
        .notes = notes};
    /** @brief Parse optional target/name/detachment and at most one literal shell command. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Create through typed operations, then select and retain the new command target unless
     * detached.
     *
     * A selection failure retains the created window and program. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
