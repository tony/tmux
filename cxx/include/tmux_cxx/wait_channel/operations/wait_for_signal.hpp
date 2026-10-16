#pragma once

#include <tmux_cxx/protocol/native/operation.hpp>
#include <tmux_cxx/wait_channel/wait_channel_wait.hpp>

#include <optional>
#include <string>

namespace tmux_cxx {
/** @brief Consume a remembered signal or own one bounded wait for a named server channel.
 * @ingroup waitchannels */
struct WaitForSignal {
    /** @brief Retain the exact channel name and optional native wait duration. */
    struct Request {
        /** @brief Server-global channel name requiring 1..128 bytes without NUL. */
        std::string channel;
        /** @brief Native wait duration of 1..750 milliseconds; stock nullopt waits indefinitely. */
        std::optional<std::uint32_t> timeout_ms = 750;
    };
    /** @brief Owned completion and pending registration, independent of server lifetime. */
    using Response = WaitChannelWait;
    /** @brief Immutable native identity, mutation effect, and required wait-channel capability. */
    static constexpr protocol::native::OperationDescription description{
        protocol::native::OperationId{58}, "wait_channel.wait",
        protocol::native::OperationEffect::mutation,
        protocol::native::capability_mask(protocol::native::Capability::wait_channels),
        protocol::native::OperationExecution::may_wait};
    /** @brief Decode the complete bounded wait request before accessing server state. */
    static Request read(protocol::native::NativePayloadReader &reader);
    /** @brief Consume a remembered signal or own one bounded wait for a named server channel. */
    static Result<Response> execute(Server &server, Request request);
    /** @copydoc tmux_cxx::LockWaitChannel::write */
    static protocol::native::OperationReply write(Response response);
};
} // namespace tmux_cxx
