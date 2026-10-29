#pragma once

#include "commands/command_description.hpp"
#include "window/layout.hpp"
#include "window_link/window_target.hpp"

#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/window/operations/previous_layout.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Resolve one stock membership target before reversing its shared window layout cycle. */
struct PreviousLayoutCommand {
    /** @brief Retain optional membership selection until command execution. */
    struct Request {
        std::optional<SessionWindowTarget>
            target; ///< Exact membership, or the live command default.
    };
    static constexpr std::array<std::string_view, 1> aliases{"prevl"}; ///< Stock tmux alias.
    static constexpr std::array operations{
        ListSessions::description.id, ListWindowLinks::description.id, ListClients::description.id,
        ListPanes::description.id,
        PreviousLayout::description.id}; ///< Target lookup and shared layout operation.
    /** @brief Target and preset restrictions for backward layout cycling. */
    static constexpr std::array<std::string_view, 2> notes{
        window_layout_support,
        "previous-layout accepts an optional exact session:index target; omission "
        "uses live queued context, client attachment, then session activity; other flags are "
        "unsupported"};
    static constexpr commands::CommandDescription description{
        .name = "previous-layout",
        .syntax = "previous-layout [-t session:index]",
        .aliases = aliases,
        .operations = operations,
        .notes = notes}; ///< Frozen spellings and native dependencies.
    /** @brief Accept an omitted or exact session:index target and reject undeclared arguments. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Resolve the current membership and invoke its shared previous-layout operation. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
