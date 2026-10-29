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
/** @brief Retain the target and arguments for one stock pane resize or zoom request. */
class PaneResizeArguments {
  public:
    /** @brief Read one flag or final count, advancing the index over a consumed value.
     * @details The index must identify an argument; rejection ends parsing. */
    bool read_argument(std::span<const std::string> arguments, std::size_t &index) {
        const auto &argument = arguments[index];
        if (argument == "-L" || argument == "-R" || argument == "-U" || argument == "-D") {
            if (direction_ || columns_ || rows_ || toggle_zoom_) {
                return false;
            }
            if (argument == "-L") {
                direction_ = PaneResizeDirection::left;
            } else if (argument == "-R") {
                direction_ = PaneResizeDirection::right;
            } else if (argument == "-U") {
                direction_ = PaneResizeDirection::up;
            } else {
                direction_ = PaneResizeDirection::down;
            }
        } else if (argument == "-x" || argument == "-y") {
            if (direction_ || cells_ || toggle_zoom_ || ++index == arguments.size()) {
                return false;
            }
            auto &dimension = argument == "-x" ? columns_ : rows_;
            if (dimension) {
                return false;
            }
            dimension = resize_cell_count(arguments[index]);
            if (!dimension) {
                return false;
            }
        } else if (argument == "-Z") {
            if (toggle_zoom_ || direction_ || cells_ || columns_ || rows_) {
                return false;
            }
            toggle_zoom_ = true;
        } else if (argument == "-t") {
            if (target_ || ++index == arguments.size()) {
                return false;
            }
            target_ = parse_pane_target(arguments[index]);
            if (!target_) {
                return false;
            }
        } else {
            if (columns_ || rows_ || cells_ || toggle_zoom_ || index + 1 != arguments.size()) {
                return false;
            }
            cells_ = resize_cell_count(argument);
            if (!cells_) {
                return false;
            }
        }
        return true;
    }

    /** @brief Require one resize form while retaining an optional target for execution.
     * @details Call only after every argument was accepted. */
    Result<ResizePaneCommand::Request> request() const {
        using Request = ResizePaneCommand::Request;
        if (!direction_ && !columns_ && !rows_ && !toggle_zoom_) {
            return std::unexpected(resize_pane_syntax_error());
        }
        if (toggle_zoom_) {
            return Request{target_, ResizePaneCommand::ZoomToggle{}};
        }
        if (direction_) {
            return Request{target_,
                           ResizePaneCommand::RelativeResize{*direction_, cells_.value_or(1)}};
        }
        return Request{target_, ResizePaneCommand::AbsoluteResize{columns_, rows_}};
    }

  private:
    std::optional<PaneTarget> target_; ///< Exact identity, offset, or live default when absent.
    std::optional<PaneResizeDirection> direction_; ///< Absent for absolute resizing or zoom.
    std::optional<std::uint32_t> cells_;           ///< Omitted relative count means one cell.
    std::optional<std::uint32_t> columns_;         ///< Omitted width remains unchanged.
    std::optional<std::uint32_t> rows_;            ///< Omitted height remains unchanged.
    bool toggle_zoom_ = false;                     ///< Excludes every resize dimension.
};
} // namespace

Result<ResizePaneCommand::Request> ResizePaneCommand::read(std::span<const std::string> arguments) {
    PaneResizeArguments resize;
    for (std::size_t index = 0; index < arguments.size(); ++index) {
        if (!resize.read_argument(arguments, index))
            return std::unexpected(resize_pane_syntax_error());
    }
    return resize.request();
}

Result<commands::CommandOutcome> ResizePaneCommand::execute(commands::CommandInvocation &invocation,
                                                            Request request) {
    const auto target = resolve_pane_target(invocation, request.target);
    if (!target)
        return std::unexpected(target.error());
    /** @brief Finish stock output without exposing the operation's copied native result. */
    const auto completed = [](const auto &) {
        return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
    };
    return std::visit(
        /** @brief Invoke the typed operation selected by the validated stock request. */
        [&invocation, &completed,
         pane = target->pane.id](auto resize) -> Result<commands::CommandOutcome> {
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
