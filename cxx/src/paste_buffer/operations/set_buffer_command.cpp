#include "set_buffer_command.hpp"

#include <type_traits>

namespace tmux_cxx {
Result<SetBufferCommand::Request>
SetBufferCommand::read(const commands::CommandArguments &arguments) {
    if (const auto name = arguments.value('b'))
        return Request{SetPasteBuffer::Request{std::string(*name), arguments.positional().front()}};
    return Request{AddPasteBuffer::Request{arguments.positional().front()}};
}

Result<commands::CommandOutcome> SetBufferCommand::execute(commands::CommandInvocation &invocation,
                                                           Request request) {
    const auto stored = std::visit(
        /** @brief Invoke the operation selected by the parsed named or automatic request. */
        [&invocation](auto typed_request) -> Result<void> {
            using Operation =
                std::conditional_t<std::is_same_v<decltype(typed_request), AddPasteBuffer::Request>,
                                   AddPasteBuffer, SetPasteBuffer>;
            auto stored = Operation::execute(invocation.server, std::move(typed_request));
            return stored ? Result<void>{} : std::unexpected(stored.error());
        },
        std::move(request));
    if (!stored) {
        return std::unexpected(stored.error());
    }
    if (const auto target =
            commands::resolve_client_command_target(invocation.server, invocation.context))
        invocation.after_hook_targets = commands::AfterHookTargets{*target, *target};
    return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
}
} // namespace tmux_cxx
