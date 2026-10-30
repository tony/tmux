#pragma once

#include "commands/command_description.hpp"
#include "pane/pane_target.hpp"
#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/pane/operations/resize_pane.hpp>
#include <tmux_cxx/pane/operations/resize_pane_to.hpp>
#include <tmux_cxx/pane/operations/toggle_pane_zoom.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/session/operations/read_session_window_selection.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <array>
#include <optional>
#include <variant>

namespace tmux_cxx {
/** @brief Adapt stock pane resizing or zoom toggling to shared typed operations. */
struct ResizePaneCommand {
    /** @brief Retain a relative border adjustment independently of its pane. */
    struct RelativeResize {
        PaneResizeDirection direction; ///< Requested border movement.
        std::uint32_t cells; ///< Positive adjustment bounded by the stock signed-integer range.
    };
    /** @brief Retain requested cell dimensions independently of their pane. */
    struct AbsoluteResize {
        std::optional<std::uint32_t>
            columns; ///< Absent preserves width; present values are positive.
        std::optional<std::uint32_t>
            rows; ///< Absent preserves height; at least one dimension is present.
    };
    /** @brief Select zoom toggling without retaining a pane or resize dimensions. */
    struct ZoomToggle {};
    /** @brief Keep a validated adjustment separate from its execution-time pane selection. */
    struct Request {
        std::optional<PaneTarget> target; ///< Exact identity, active-pane offset, or live default.
        std::variant<RelativeResize, AbsoluteResize, ZoomToggle>
            adjustment; ///< One supported form.
    };
    static constexpr std::array<std::string_view, 1> aliases{"resizep"}; ///< Stock alias.
    static constexpr std::array operations{
        ResizePane::description.id,     ResizePaneTo::description.id,
        TogglePaneZoom::description.id, ListClients::description.id,
        ListSessions::description.id,   ListWindowLinks::description.id,
        ListPanes::description.id,      ReadSessionWindowSelection::description.id};
    ///< All supported adjustments and target queries are required.
    /** @brief Supported resize forms and numeric bounds owned by pane layout operations. */
    static constexpr std::array<std::string_view, 3> notes{
        pane_target_support, pane_command_target_support,
        "resize-pane requires an isolated zoom toggle, one direction with "
        "optional count, or absolute dimensions in 1..2147483647; zero, percentages, mixed forms, "
        "and mouse resizing are unsupported; repeated flags retain their values and the last "
        "value selects execution"};
    static constexpr std::array flags{
        commands::CommandFlag{'L', commands::CommandFlagArgument::none},
        commands::CommandFlag{'R', commands::CommandFlagArgument::none},
        commands::CommandFlag{'U', commands::CommandFlagArgument::none},
        commands::CommandFlag{'D', commands::CommandFlagArgument::none},
        commands::CommandFlag{'Z', commands::CommandFlagArgument::none},
        commands::CommandFlag{'t', commands::CommandFlagArgument::required},
        commands::CommandFlag{'x', commands::CommandFlagArgument::required},
        commands::CommandFlag{'y', commands::CommandFlagArgument::required}};
    ///< Shared short-flag parsing preserves repeated values for command hook formats.
    static constexpr commands::CommandDescription description{
        .name = "resize-pane",
        .syntax = "resize-pane [-t target-pane] (-L|-R|-U|-D [cells] | -x columns [-y rows] | -y "
                  "rows | -Z)",
        .aliases = aliases,
        .operations = operations,
        .notes = notes,
        .after_hook = HookDescription{"after-resize-pane", HookScope::session},
        .arguments = commands::CommandArgumentSyntax{flags, 0, 1}};
    ///< Stock spellings, typed prerequisites, and successful command hook.
    /** @brief Accept an optional pane target and require one resize form or an isolated zoom
     * toggle. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Invoke the shared pane operation and return a completed command. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
