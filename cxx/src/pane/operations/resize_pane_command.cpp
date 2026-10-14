#include "resize_pane_command.hpp"

#include "pane/pane_target.hpp"

#include <charconv>
#include <concepts>
#include <limits>
#include <optional>

namespace tmux_cxx {
namespace {
/** @brief Return the resize grammar supported before any layout effects. */
TmuxError resize_pane_syntax_error() {
    return {TmuxErrorCode::invalid_argument,
            "supported syntax: resize-pane -t %pane (-L|-R|-U|-D [cells] | -x columns [-y rows] | "
            "-y rows | -Z)"};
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

Result<ResizePaneCommand::Request> ResizePaneCommand::read(std::span<const std::string> arguments) {
    std::optional<PaneId> pane;
    std::optional<PaneResizeDirection> direction;
    std::optional<std::uint32_t> cells;
    std::optional<std::uint32_t> columns;
    std::optional<std::uint32_t> rows;
    bool toggle_zoom = false;
    for (std::size_t index = 0; index < arguments.size(); ++index) {
        const auto &argument = arguments[index];
        if (argument == "-L" || argument == "-R" || argument == "-U" || argument == "-D") {
            if (direction || columns || rows || toggle_zoom) {
                return std::unexpected(resize_pane_syntax_error());
            }
            if (argument == "-L") {
                direction = PaneResizeDirection::left;
            } else if (argument == "-R") {
                direction = PaneResizeDirection::right;
            } else if (argument == "-U") {
                direction = PaneResizeDirection::up;
            } else {
                direction = PaneResizeDirection::down;
            }
        } else if (argument == "-x" || argument == "-y") {
            if (direction || cells || toggle_zoom || ++index == arguments.size()) {
                return std::unexpected(resize_pane_syntax_error());
            }
            auto &dimension = argument == "-x" ? columns : rows;
            if (dimension) {
                return std::unexpected(resize_pane_syntax_error());
            }
            dimension = resize_cell_count(arguments[index]);
            if (!dimension) {
                return std::unexpected(resize_pane_syntax_error());
            }
        } else if (argument == "-Z") {
            if (toggle_zoom || direction || cells || columns || rows) {
                return std::unexpected(resize_pane_syntax_error());
            }
            toggle_zoom = true;
        } else if (argument == "-t") {
            if (pane || ++index == arguments.size()) {
                return std::unexpected(resize_pane_syntax_error());
            }
            pane = parse_pane_target(arguments[index]);
            if (!pane) {
                return std::unexpected(resize_pane_syntax_error());
            }
        } else {
            if (columns || rows || cells || toggle_zoom || index + 1 != arguments.size()) {
                return std::unexpected(resize_pane_syntax_error());
            }
            cells = resize_cell_count(argument);
            if (!cells) {
                return std::unexpected(resize_pane_syntax_error());
            }
        }
    }
    if (!pane || (!direction && !columns && !rows && !toggle_zoom)) {
        return std::unexpected(resize_pane_syntax_error());
    }
    if (toggle_zoom) {
        return Request{TogglePaneZoom::Request{*pane}};
    }
    if (direction) {
        return Request{ResizePane::Request{*pane, *direction, cells.value_or(1)}};
    }
    return Request{ResizePaneTo::Request{*pane, columns, rows}};
}

Result<commands::CommandOutcome> ResizePaneCommand::execute(commands::CommandInvocation &invocation,
                                                            Request request) {
    /** @brief Finish stock output without exposing the operation's copied native result. */
    const auto completed = [](const auto &) {
        return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
    };
    return std::visit(
        /** @brief Invoke the typed operation selected by the validated stock request. */
        [&invocation, &completed](auto resize) -> Result<commands::CommandOutcome> {
            if constexpr (std::same_as<decltype(resize), ResizePane::Request>) {
                return ResizePane::execute(invocation.server, resize).transform(completed);
            } else if constexpr (std::same_as<decltype(resize), ResizePaneTo::Request>) {
                return ResizePaneTo::execute(invocation.server, resize).transform(completed);
            } else {
                return TogglePaneZoom::execute(invocation.server, resize).transform(completed);
            }
        },
        request);
}
} // namespace tmux_cxx
