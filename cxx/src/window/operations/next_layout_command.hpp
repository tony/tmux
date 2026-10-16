#pragma once

#include "commands/command_description.hpp"
#include "window/layout.hpp"
#include "window_link/window_target.hpp"

#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/window/operations/next_layout.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Resolve one stock membership target before advancing its shared window layout. */
struct NextLayoutCommand {
    /** @brief Retain an explicit membership target until command execution. */
    struct Request {
        SessionWindowTarget target; ///< Exact session and window index.
    };
    static constexpr std::array<std::string_view, 1> aliases{"nextl"}; ///< Stock tmux alias.
    static constexpr std::array operations{
        ListSessions::description.id, ListWindowLinks::description.id,
        NextLayout::description.id}; ///< Target lookup and shared layout operation.
    /** @brief Target and preset restrictions for forward layout cycling. */
    static constexpr std::array<std::string_view, 2> notes{
        window_layout_support, "next-layout requires an exact session:index target; implicit "
                               "targets and other flags are unsupported"};
    static constexpr commands::CommandDescription description{
        .name = "next-layout",
        .syntax = "next-layout -t session:index",
        .aliases = aliases,
        .operations = operations,
        .notes = notes}; ///< Frozen spellings and native dependencies.
    /** @brief Require one exact session:index target and reject undeclared arguments. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Resolve the current membership and invoke its shared next-layout operation. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
