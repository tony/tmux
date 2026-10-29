#pragma once

#include "commands/command_description.hpp"
#include "window/layout.hpp"
#include "window/operations/next_layout_command.hpp"
#include "window/operations/previous_layout_command.hpp"
#include "window_link/window_target.hpp"
#include <tmux_cxx/window/operations/select_layout.hpp>

#include <array>
#include <variant>

namespace tmux_cxx {
/** @brief Resolve a stock window target before selecting or cycling its shared pane arrangement.
 */
struct SelectLayoutCommand {
    /** @brief Retain optional membership selection and a validated exact preset name. */
    struct PresetRequest {
        std::optional<SessionWindowTarget>
            target;                ///< Exact membership, or the live command default.
        WindowLayoutPreset preset; ///< Shared-window arrangement selected by its stock name.
    };
    using Request =
        std::variant<PresetRequest, NextLayoutCommand::Request,
                     PreviousLayoutCommand::Request>; ///< One unambiguous layout selection.
    static constexpr std::array<std::string_view, 1> aliases{"selectl"}; ///< Stock tmux alias.
    static constexpr std::array operations{
        ListSessions::description.id,  ListWindowLinks::description.id, ListClients::description.id,
        ListPanes::description.id,     SelectLayout::description.id,    NextLayout::description.id,
        PreviousLayout::description.id}; ///< Lookup and every supported layout operation.
    /** @brief Preset selection and cycle restrictions owned by layout commands. */
    static constexpr std::array<std::string_view, 2> notes{
        window_layout_support,
        "select-layout accepts an optional exact session:index target and requires a named preset "
        "or one cycle direction; omission uses live queued context, client attachment, then "
        "session activity; "
        "name prefixes and other flags are unsupported"};
    /** @brief Borrow stock spellings and the typed layout dependency for startup validation. */
    static constexpr commands::CommandDescription description{
        .name = "select-layout",
        .syntax =
            "select-layout [-t session:index] preset | select-layout (-n|-p) [-t session:index]",
        .aliases = aliases,
        .operations = operations,
        .notes = notes};
    /** @brief Accept an optional membership target and require one preset or cycle direction. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Delegate one validated layout choice to its shared typed operation. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
