#pragma once

#include <tmux_cxx/protocol/native/operation.hpp>

#include <string>

namespace tmux_cxx {
/** @brief Wake current named-channel waiters or apply tmux's remembered-signal transition.
 * @ingroup waitchannels */
struct SignalWaitChannel {
    /** @brief Retain the exact channel name. */
    struct Request {
        /** @brief Server-global channel name requiring 1..128 bytes without NUL. */
        std::string channel;
    };
    /** @brief Successful named-channel transition with no snapshot payload. */
    using Response = void;
    /** @brief Immutable native identity, mutation effect, and required wait-channel capability. */
    static constexpr protocol::native::OperationDescription description{
        protocol::native::OperationId{59}, "wait_channel.signal",
        protocol::native::OperationEffect::mutation,
        protocol::native::capability_mask(protocol::native::Capability::wait_channels)};
    /** @brief Decode the complete channel request before accessing server state. */
    static Request read(protocol::native::NativePayloadReader &reader);
    /** @brief Wake current named-channel waiters or apply tmux's remembered-signal transition. */
    static Result<Response> execute(Server &server, Request request);
    /** @brief Encode a successful channel transition with an empty native payload. */
    static protocol::native::OperationReply write();
};
} // namespace tmux_cxx
