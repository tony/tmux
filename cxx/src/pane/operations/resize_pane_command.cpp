#include "resize_pane_command.hpp"

#include "pane/pane_target.hpp"

#include <charconv>
#include <concepts>
#include <limits>
#include <optional>
#include <utility>

namespace tmux_cxx {
namespace {
/** @brief Return the resize grammar supported before any layout effects. */
TmuxError resize_pane_syntax_error() {
    return {TmuxErrorCode::invalid_argument,
            "supported syntax: " + std::string(ResizePaneCommand::description.syntax)};
}

/** @brief Parse a complete positive cell count within stock tmux's signed integer bound. */
std::optional<std::uint32_t> resize_cell_count(std::string_view argument) {
    std::uint32_t count = 0;
    const auto parsed = std::from_chars(argument.data(), argument.data() + argument.size(), count);
    if (parsed.ec != std::errc{} || count == 0 ||
        count > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) ||
        parsed.ptr != argument.data() + argument.size()) {
        return std::nullopt;
    }
    return count;
}
} // namespace

Result<ResizePaneCommand::Request>
ResizePaneCommand::read(const commands::CommandArguments &arguments) {
    std::optional<PaneTarget> target;
    if (const auto text = arguments.value('t')) {
        target = parse_pane_target(*text);
        if (!target)
            return std::unexpected(resize_pane_syntax_error());
    }
    std::optional<PaneResizeDirection> direction;
    for (const auto &[flag, value] : {std::pair{'L', PaneResizeDirection::left},
                                      {'R', PaneResizeDirection::right},
                                      {'U', PaneResizeDirection::up},
                                      {'D', PaneResizeDirection::down}}) {
        if (!arguments.flag(flag))
            continue;
        if (direction)
            return std::unexpected(resize_pane_syntax_error());
        direction = value;
    }
    const bool absolute = arguments.flag('x') || arguments.flag('y');
    if (arguments.flag('Z')) {
        if (direction || absolute || !arguments.positional().empty())
            return std::unexpected(resize_pane_syntax_error());
        return Request{target, ZoomToggle{}};
    }
    if (direction) {
        if (absolute)
            return std::unexpected(resize_pane_syntax_error());
        const auto cells = arguments.positional().empty()
                               ? std::optional<std::uint32_t>{1}
                               : resize_cell_count(arguments.positional().front());
        if (!cells)
            return std::unexpected(resize_pane_syntax_error());
        return Request{target, RelativeResize{*direction, *cells}};
    }
    if (!absolute || !arguments.positional().empty())
        return std::unexpected(resize_pane_syntax_error());
    AbsoluteResize size{};
    for (const auto flag : {'x', 'y'}) {
        if (const auto text = arguments.value(flag)) {
            auto &dimension = flag == 'x' ? size.columns : size.rows;
            dimension = resize_cell_count(*text);
            if (!dimension)
                return std::unexpected(resize_pane_syntax_error());
        }
    }
    return Request{target, size};
}

Result<commands::CommandOutcome> ResizePaneCommand::execute(commands::CommandInvocation &invocation,
                                                            Request request) {
    const auto target = resolve_pane_command_target(invocation, request.target);
    if (!target)
        return std::unexpected(target.error());
    /** @brief Finish stock output without exposing the operation's copied native result. */
    const auto completed = [&invocation, &target](const auto &) {
        invocation.after_hook_targets = commands::AfterHookTargets{*target, *target};
        return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
    };
    return std::visit(
        /** @brief Invoke the typed operation selected by the validated stock request. */
        [&invocation, &completed,
         pane = target->pane](auto resize) -> Result<commands::CommandOutcome> {
            if constexpr (std::same_as<decltype(resize), RelativeResize>) {
                return ResizePane::execute(invocation.server,
                                           {pane, resize.direction, resize.cells})
                    .transform(completed);
            } else if constexpr (std::same_as<decltype(resize), AbsoluteResize>) {
                return ResizePaneTo::execute(invocation.server, {pane, resize.columns, resize.rows})
                    .transform(completed);
            } else {
                return TogglePaneZoom::execute(invocation.server, {pane}).transform(completed);
            }
        },
        request.adjustment);
}
} // namespace tmux_cxx
