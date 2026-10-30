#include "window/operations/select_layout_command.hpp"

#include <algorithm>
#include <concepts>
#include <utility>

namespace tmux_cxx {
namespace {
/** @brief Retain the queued pane for omission, or the explicit membership's active pane before
 * layout changes. */
Result<commands::CommandTarget>
select_layout_target(commands::CommandInvocation &invocation,
                     const std::optional<SessionWindowTarget> &requested) {
    if (!requested)
        return commands::resolve_default_command_target(invocation.server, invocation.context);
    const auto membership = resolve_window_link_target(invocation, requested);
    if (!membership)
        return std::unexpected(membership.error());
    const auto panes = ListPanes::execute(invocation.server, {membership->window});
    if (!panes)
        return std::unexpected(panes.error());
    const auto active = std::ranges::find(*panes, true, &PaneSnapshot::active);
    if (active == panes->end())
        return std::unexpected(
            TmuxError{TmuxErrorCode::not_found, "selected window has no active pane"});
    return commands::CommandTarget{membership->session, membership->id, membership->window,
                                   active->id};
}
} // namespace

Result<SelectLayoutCommand::Request>
SelectLayoutCommand::read(const commands::CommandArguments &arguments) {
    const bool next = arguments.flag('n');
    const bool previous = arguments.flag('p');
    const bool cycle = next || previous;
    const bool has_preset = !arguments.positional().empty();
    if ((next && previous) || (cycle && has_preset) || (!cycle && !has_preset))
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "supported syntax: " + std::string(description.syntax)});
    std::optional<SessionWindowTarget> target;
    if (const auto text = arguments.value('t')) {
        auto parsed = parse_session_window_target(*text);
        if (!parsed)
            return std::unexpected(parsed.error());
        if (!parsed->index)
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                             "window target requires an explicit index"});
        target = std::move(*parsed);
    }
    if (cycle)
        return Request{std::move(target), next ? CycleDirection::next : CycleDirection::previous};
    const auto preset = std::ranges::find(window_layout_presets, arguments.positional().front(),
                                          &WindowLayoutPresetDescription::name);
    if (preset == window_layout_presets.end())
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "unsupported window layout preset"});
    return Request{std::move(target), preset->preset};
}

Result<commands::CommandOutcome>
SelectLayoutCommand::execute(commands::CommandInvocation &invocation, Request request) {
    const auto target = select_layout_target(invocation, request.target);
    if (!target)
        return std::unexpected(target.error());
    const auto arranged = std::visit(
        /** @brief Apply one typed layout operation to the already resolved shared window. */
        [&invocation, window = target->window](auto selection) -> Result<WindowSnapshot> {
            if constexpr (std::same_as<decltype(selection), WindowLayoutPreset>) {
                return SelectLayout::execute(invocation.server, {window, selection});
            } else {
                return selection == CycleDirection::next
                           ? NextLayout::execute(invocation.server, {window})
                           : PreviousLayout::execute(invocation.server, {window});
            }
        },
        request.selection);
    if (!arranged)
        return std::unexpected(arranged.error());
    invocation.after_hook_targets = commands::AfterHookTargets{*target, *target};
    return commands::CommandOutcome{};
}
} // namespace tmux_cxx
