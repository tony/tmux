#include "paste_buffer_command.hpp"

#include "paste_buffer/pane_paste.hpp"

#include <optional>
#include <utility>

namespace tmux_cxx {
Result<PasteBufferCommand::Request>
PasteBufferCommand::read(const commands::CommandArguments &arguments) {
    Request request{};
    if (const auto name = arguments.value('b'))
        request.name.emplace(*name);
    if (const auto text = arguments.value('t')) {
        request.target = parse_pane_target(*text);
        if (!request.target)
            return std::unexpected(
                TmuxError{TmuxErrorCode::invalid_argument,
                          "supported syntax: " + std::string(description.syntax)});
    }
    return request;
}

Result<commands::CommandReply> PasteBufferCommand::execute(commands::CommandInvocation &invocation,
                                                           Request request) {
    const auto target = resolve_pane_command_target(invocation, request.target);
    if (!target)
        return std::unexpected(target.error());
    auto paste = PanePaste::prepare(invocation.server, target->pane, request.name);
    if (!paste) {
        return std::unexpected(paste.error());
    }
    const auto admitted = paste->admit(invocation.server);
    if (!admitted && admitted.error().code != TmuxErrorCode::backpressure)
        return std::unexpected(admitted.error());
    invocation.after_hook_targets = commands::AfterHookTargets{*target, *target};
    if (admitted)
        return commands::CommandReply{commands::CommandOutcome{}};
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
