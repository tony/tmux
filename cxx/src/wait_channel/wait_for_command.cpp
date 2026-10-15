#include "wait_channel/wait_for_command.hpp"

#include "wait_channel/wait_channel_store.hpp"
#include <tmux_cxx/server/server.hpp>

#include <algorithm>
#include <optional>
#include <utility>

namespace tmux_cxx {
Result<WaitForCommand::Request> WaitForCommand::read(std::span<const std::string> arguments) {
    bool signal = false, lock = false, unlock = false;
    std::size_t index = 0;
    for (; index < arguments.size(); ++index) {
        const auto &argument = arguments[index];
        if (argument == "--") {
            ++index;
            break;
        }
        if (argument.size() < 2 || argument.front() != '-')
            break;
        for (const char flag : std::string_view(argument).substr(1)) {
            switch (flag) {
            case 'S':
                signal = true;
                break;
            case 'L':
                lock = true;
                break;
            case 'U':
                unlock = true;
                break;
            default:
                return std::unexpected(
                    TmuxError{TmuxErrorCode::invalid_argument, "unsupported wait-for flag"});
            }
        }
    }
    if (arguments.size() - index != 1)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "wait-for requires one channel"});
    if (auto valid = WaitChannelStore::validate_name(arguments[index]); !valid)
        return std::unexpected(valid.error());
    const auto action = signal   ? Action::signal
                        : lock   ? Action::lock
                        : unlock ? Action::unlock
                                 : Action::wait;
    return Request{action, arguments[index]};
}
Result<commands::CommandReply> WaitForCommand::execute(commands::CommandInvocation &invocation,
                                                       Request request) {
    if (request.action == Action::signal) {
        auto signalled =
            SignalWaitChannel::execute(invocation.server, {std::move(request.channel)});
        if (!signalled)
            return std::unexpected(signalled.error());
        return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
    }
    if (request.action == Action::unlock) {
        auto unlocked = UnlockWaitChannel::execute(invocation.server, {std::move(request.channel)});
        if (!unlocked)
            return std::unexpected(unlocked.error());
        return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
    }
    if (request.action != Action::wait && request.action != Action::lock)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "invalid wait-for action"});
    const auto client = invocation.context.client;
    if (!client || client->value == 0)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "wait-for requires an invoking client"});
    const auto clients = ListClients::execute(invocation.server, {});
    if (!clients)
        return std::unexpected(clients.error());
    if (std::ranges::find(*clients, *client, &ClientSnapshot::id) == clients->end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client no longer exists"});
    auto waiting =
        request.action == Action::lock
            ? LockWaitChannel::execute(invocation.server,
                                       {std::move(request.channel), std::nullopt})
            : WaitForSignal::execute(invocation.server, {std::move(request.channel), std::nullopt});
    if (!waiting)
        return std::unexpected(waiting.error());
    auto ready = waiting->poll();
    if (!ready)
        return std::unexpected(ready.error());
    if (*ready)
        return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
    const auto deadline = waiting->next_deadline();
    /** @brief Resume the owned registration once without resolving targets or reissuing its
     * operation. */
    auto resume = [wait = std::move(*waiting)](commands::CommandInvocation &) mutable
        -> Result<std::optional<commands::CommandOutcome>> {
        auto complete = wait.poll();
        if (!complete)
            return std::unexpected(complete.error());
        if (*complete)
            return std::optional{
                commands::CommandOutcome{"", commands::ClientContinuation::unchanged}};
        return std::optional<commands::CommandOutcome>{};
    };
    return commands::PendingCommand{deadline, std::move(resume)};
}
} // namespace tmux_cxx
