#include "paste_buffer_command.hpp"

#include "paste_buffer/pane_paste.hpp"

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

Result<commands::CommandReply> PasteBufferCommand::execute(commands::CommandInvocation &invocation,
                                                           Request request) {
    const auto target = resolve_pane_target(invocation, request.target);
    if (!target)
        return std::unexpected(target.error());
    auto paste = PanePaste::prepare(invocation.server, target->pane.id, request.name);
    if (!paste) {
        return std::unexpected(paste.error());
    }
    const auto admitted = paste->admit(invocation.server);
    if (admitted)
        return commands::CommandReply{commands::CommandOutcome{}};
    if (admitted.error().code != TmuxErrorCode::backpressure)
        return std::unexpected(admitted.error());
    /** @brief Retry only admission of the original paste; permanent destination failures retire the
     * wait. */
    auto resume = [paste = std::move(*paste)](commands::CommandInvocation &current) mutable
        -> Result<std::optional<commands::CommandOutcome>> {
        const auto result = paste.admit(current.server);
        if (result)
            return commands::CommandOutcome{};
        if (result.error().code == TmuxErrorCode::backpressure)
            return std::nullopt;
        return std::unexpected(result.error());
    };
    return commands::CommandReply{commands::PendingCommand{std::nullopt, std::move(resume)}};
}
} // namespace tmux_cxx
