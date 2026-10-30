#pragma once

#include "commands/command_description.hpp"
#include "pane/pane_target.hpp"

#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/pane/operations/read_copy_mode.hpp>
#include <tmux_cxx/pane/operations/send_pane_input.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/session/operations/read_session_window_selection.hpp>
#include <tmux_cxx/window/operations/read_window_options.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Send a target session's prefix through its pane's mode table or program input. */
struct SendPrefixCommand {
    /** @brief Retain prefix choice and unresolved pane selection until execution. */
    struct Request {
        std::optional<PaneTarget> target; ///< Exact identity, active-pane offset, or live default.
        bool secondary = false;           ///< Select prefix2 instead of prefix.
    };
    static constexpr std::array<std::string_view, 0> aliases{}; ///< No alternate stock spelling.
    static constexpr std::array operations{
        SendPaneInput::description.id,     ReadCopyMode::description.id,
        ReadWindowOptions::description.id, ListClients::description.id,
        ListSessions::description.id,      ListWindowLinks::description.id,
        ListPanes::description.id,         ReadSessionWindowSelection::description.id};
    ///< Direct prerequisites; matched mode bindings declare their own operation dependencies.
    static constexpr std::array<std::string_view, 2> notes{
        pane_target_support,
        "explicit pane identities use the most active containing session's prefix; None and "
        "unbound copy-mode keys do nothing; mode input invokes registered bindings; "
        "program-input pressure retains the original pane and byte; cancellation discards only "
        "unadmitted input; after-send-prefix remains unsupported"};
    ///< Prefix ownership, mode routing, and bounded continuation guarantees.
    static constexpr std::array flags{
        commands::CommandFlag{'2', commands::CommandFlagArgument::none},
        commands::CommandFlag{'t', commands::CommandFlagArgument::required}};
    ///< Stock flags with shared grouping and last-value semantics.
    static constexpr commands::CommandDescription description{
        .name = "send-prefix",
        .syntax = "send-prefix [-2] [-t target-pane]",
        .aliases = aliases,
        .operations = operations,
        .notes = notes,
        .arguments = commands::CommandArgumentSyntax{flags, 0, 0}};
    ///< Entity-owned stock command declaration.
    /** @brief Validate the optional pane target after shared flag parsing. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Invoke a registered mode binding or admit the selected byte, suspending only for
     * program-input capacity. */
    static Result<commands::CommandReply> execute(commands::CommandInvocation &invocation,
                                                  Request request);
};
} // namespace tmux_cxx
