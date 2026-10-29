#include "window/operations/select_layout_command.hpp"

#include <algorithm>
#include <concepts>
#include <utility>

namespace tmux_cxx {
Result<SelectLayoutCommand::Request>
SelectLayoutCommand::read(std::span<const std::string> arguments) {
    if (arguments.size() != 1 && arguments.size() != 3) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument,
                      "supported syntax: " + std::string(SelectLayoutCommand::description.syntax)});
    }
    const bool next = arguments.front() == "-n" || arguments.back() == "-n";
    const bool previous = arguments.front() == "-p" || arguments.back() == "-p";
    if (next && previous) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "layout cycle directions conflict"});
    }
    if (next) {
        auto request = NextLayoutCommand::read(arguments.front() == "-n" ? arguments.subspan(1)
                                                                         : arguments.first(2));
        if (!request) {
            return std::unexpected(request.error());
        }
        return Request{std::move(*request)};
    }
    if (previous) {
        auto request = PreviousLayoutCommand::read(arguments.front() == "-p" ? arguments.subspan(1)
                                                                             : arguments.first(2));
        if (!request) {
            return std::unexpected(request.error());
        }
        return Request{std::move(*request)};
    }
    std::optional<SessionWindowTarget> target;
    if (arguments.size() == 3) {
        if (arguments[0] != "-t") {
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument, "window target requires explicit -t"});
        }
        auto parsed = parse_session_window_target(arguments[1]);
        if (!parsed)
            return std::unexpected(parsed.error());
        if (!parsed->index) {
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                             "window target requires an explicit index"});
        }
        target = std::move(*parsed);
    }
    const auto preset = std::ranges::find(window_layout_presets, arguments.back(),
                                          &WindowLayoutPresetDescription::name);
    if (preset == window_layout_presets.end()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "unsupported window layout preset"});
    }
    return Request{PresetRequest{std::move(target), preset->preset}};
}

Result<commands::CommandOutcome>
SelectLayoutCommand::execute(commands::CommandInvocation &invocation, Request request) {
    return std::visit(
        /** @brief Preserve each parsed request's typed operation and shared target validation. */
        [&invocation](auto selection) -> Result<commands::CommandOutcome> {
            if constexpr (std::same_as<decltype(selection), NextLayoutCommand::Request>) {
                return NextLayoutCommand::execute(invocation, std::move(selection));
            } else if constexpr (std::same_as<decltype(selection),
                                              PreviousLayoutCommand::Request>) {
                return PreviousLayoutCommand::execute(invocation, std::move(selection));
            } else {
                const auto membership = resolve_window_link_target(invocation, selection.target);
                if (!membership) {
                    return std::unexpected(membership.error());
                }
                const auto arranged = SelectLayout::execute(invocation.server,
                                                            {membership->window, selection.preset});
                if (!arranged) {
                    return std::unexpected(arranged.error());
                }
                return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
            }
        },
        std::move(request));
}
} // namespace tmux_cxx
