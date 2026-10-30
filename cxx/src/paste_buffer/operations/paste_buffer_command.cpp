#include "paste_buffer_command.hpp"

#include <optional>
#include <utility>

namespace tmux_cxx {
namespace {
/** @brief Return the exact stock subset advertised by this command adapter. */
TmuxError paste_buffer_syntax_error() {
    return {TmuxErrorCode::invalid_argument,
            "supported syntax: " + std::string(PasteBufferCommand::description.syntax)};
}
} // namespace

Result<PasteBufferCommand::Request>
PasteBufferCommand::read(std::span<const std::string> arguments) {
    std::optional<std::string> name;
    std::optional<PaneTarget> target;
    for (std::size_t index = 0; index < arguments.size(); ++index) {
        const auto &option = arguments[index];
        if (option != "-b" && option != "-t") {
            return std::unexpected(paste_buffer_syntax_error());
        }
        if (++index == arguments.size()) {
            return std::unexpected(paste_buffer_syntax_error());
        }
        if (option == "-b") {
            if (name) {
                return std::unexpected(paste_buffer_syntax_error());
            }
            name = arguments[index];
        } else {
            if (target) {
                return std::unexpected(paste_buffer_syntax_error());
            }
            target = parse_pane_target(arguments[index]);
            if (!target) {
                return std::unexpected(paste_buffer_syntax_error());
            }
        }
    }
    return Request{std::move(name), target};
}

Result<commands::CommandOutcome>
PasteBufferCommand::execute(commands::CommandInvocation &invocation, Request request) {
    const auto target = resolve_pane_target(invocation, request.target);
    if (!target)
        return std::unexpected(target.error());
    const auto pasted =
        request.name ? PasteBufferIntoPane::execute(invocation.server,
                                                    {std::move(*request.name), target->pane.id})
                     : PasteTopBuffer::execute(invocation.server, {target->pane.id});
    if (!pasted) {
        return std::unexpected(pasted.error());
    }
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
