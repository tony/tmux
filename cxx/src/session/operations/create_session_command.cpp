#include "create_session_command.hpp"

#include "client/operations/attach_session_command.hpp"
#include "client/stock_client_lifecycle.hpp"

namespace tmux_cxx {
Result<CreateSessionCommand::Request>
CreateSessionCommand::read(const commands::CommandArguments &arguments) {
    return NewSessionOptions::read(arguments);
}

commands::ClientContinuation CreateSessionCommand::continuation(const Request &request) noexcept {
    return request.detached ? commands::ClientContinuation::unchanged
                            : commands::ClientContinuation::attached;
}

Result<commands::CommandOutcome>
CreateSessionCommand::execute(commands::CommandInvocation &invocation, Request request) {
    if (request.detached) {
        auto created = CreateSession::execute(
            invocation.server, {std::move(request.name), std::move(request.command)});
        if (!created)
            return std::unexpected(created.error());
        const commands::CommandTarget target{created->id, created->link, created->window,
                                             created->pane};
        invocation.after_hook_targets = commands::AfterHookTargets{target, target};
        return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
    }
    if (!invocation.context.client)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument,
                      "new-session requires an invoking client unless detached"});
    auto preparation =
        StockClientLifecycle::prepare_attachment(invocation.server, *invocation.context.client);
    if (!preparation)
        return std::unexpected(preparation.error());
    auto created = CreateSession::execute(
        invocation.server,
        {std::move(request.name), std::move(request.command), preparation->initial_size()});
    if (!created) {
        if (auto restored = preparation->restore(); !restored)
            return std::unexpected(restored.error());
        return std::unexpected(created.error());
    }
    auto attached =
        AttachSessionCommand::execute(invocation, {"$" + std::to_string(created->id.value)});
    if (attached) {
        preparation->commit();
        const commands::CommandTarget target{created->id, created->link, created->window,
                                             created->pane};
        invocation.after_hook_targets = commands::AfterHookTargets{target, target};
    }
    return attached;
}
} // namespace tmux_cxx
