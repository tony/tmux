#pragma once

#include "commands/command_description.hpp"
#include "window/layout.hpp"
#include "window_link/window_target.hpp"
#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/window/operations/next_layout.hpp>
#include <tmux_cxx/window/operations/previous_layout.hpp>
#include <tmux_cxx/window/operations/select_layout.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <array>
#include <variant>

namespace tmux_cxx {
/** @brief Resolve a stock window target before selecting or cycling its shared pane arrangement.
 */
struct SelectLayoutCommand {
    /** @brief Choose a direction through the shared window's named layout cycle. */
    enum class CycleDirection { next, previous };
    /** @brief Keep one layout choice separate from execution-time membership resolution. */
    struct Request {
        std::optional<SessionWindowTarget>
            target; ///< Exact membership, or the live command default.
        std::variant<WindowLayoutPreset, CycleDirection>
            selection; ///< One named arrangement or cycle direction.
    };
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
        "repeated flags retain their values and the last target selects execution; name prefixes "
        "and other flags are unsupported"};
    static constexpr std::array flags{
        commands::CommandFlag{'n', commands::CommandFlagArgument::none},
        commands::CommandFlag{'p', commands::CommandFlagArgument::none},
        commands::CommandFlag{'t', commands::CommandFlagArgument::required}};
    ///< Layout cycling and target values retained for command hook formats.
    /** @brief Borrow stock spellings and the typed layout dependency for startup validation. */
    static constexpr commands::CommandDescription description{
        .name = "select-layout",
        .syntax =
            "select-layout [-t session:index] preset | select-layout (-n|-p) [-t session:index]",
        .aliases = aliases,
        .operations = operations,
        .notes = notes,
        .after_hook = HookDescription{"after-select-layout", HookScope::session},
        .arguments = commands::CommandArgumentSyntax{flags, 0, 1}};
    /** @brief Accept an optional membership target and require one preset or cycle direction. */
    static Result<Request> read(const commands::CommandArguments &arguments);
    /** @brief Delegate one validated layout choice to its shared typed operation. */
    static Result<commands::CommandOutcome> execute(commands::CommandInvocation &invocation,
                                                    Request request);
};
} // namespace tmux_cxx
