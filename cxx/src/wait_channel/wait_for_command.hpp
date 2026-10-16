#pragma once

#include "commands/command_description.hpp"
#include "wait_channel/wait_channel_store.hpp"
#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/wait_channel/operations/lock_wait_channel.hpp>
#include <tmux_cxx/wait_channel/operations/signal_wait_channel.hpp>
#include <tmux_cxx/wait_channel/operations/unlock_wait_channel.hpp>
#include <tmux_cxx/wait_channel/operations/wait_for_signal.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Adapt tmux wait-for flags to server-owned signal and global lock operations. */
struct WaitForCommand {
    /** @brief Select one upstream named-channel transition. */
    enum class Action : std::uint32_t { wait, signal, lock, unlock };
    /** @brief Retain one parsed action and its exact channel spelling. */
    struct Request {
        Action action;       ///< Closed wait, signal, lock, or unlock choice.
        std::string channel; ///< Validated channel name owned through execution.
    };
    static constexpr std::array<std::string_view, 1> aliases{"wait"}; ///< Upstream short spelling.
    static constexpr std::array<protocol::native::OperationId, 5> operations{
        WaitForSignal::description.id, SignalWaitChannel::description.id,
        LockWaitChannel::description.id, UnlockWaitChannel::description.id,
        ListClients::description.id}; ///< Required typed transitions and live-client validation.
    /** @brief Signal and lock behavior shared with pending client commands. */
    static constexpr std::array<std::string_view, 2> notes{
        wait_channel_name_support,
        "wait-for supports named signals and global locks; combined flags prefer -S, then -L, then "
        "-U; pending waits suspend only their client queue"};
    static constexpr commands::CommandDescription description{
        .name = "wait-for",
        .syntax = "wait-for [-SLU] [--] channel",
        .aliases = aliases,
        .operations = operations,
        .notes = notes}; ///< Immutable stock command metadata.
    /** @brief Parse grouped flags with upstream signal, lock, then unlock precedence before
     * execution. */
    static Result<Request> read(std::span<const std::string> arguments);
    /** @brief Complete a transition or own an indefinite wait without blocking other client queues.
     * @details Wait and lock require a live invoking client; signal and unlock accept server-owned
     * contexts.
     */
    static Result<commands::CommandReply> execute(commands::CommandInvocation &invocation,
                                                  Request request);
};
} // namespace tmux_cxx
