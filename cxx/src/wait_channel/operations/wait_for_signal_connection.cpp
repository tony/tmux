#include "connection/native_server_channel.hpp"
#include <tmux_cxx/wait_channel/operations/wait_for_signal.hpp>

#include <stdexcept>

namespace tmux_cxx {
/** @copybrief tmux_cxx::ServerConnection::wait_for_signal */
Result<void> ServerConnection::wait_for_signal(std::string channel, std::uint32_t timeout_ms) try {
    if (timeout_ms == 0 || timeout_ms > 750) {
        return std::unexpected(
            channel_->operation_error(WaitForSignal::description, TmuxErrorCode::invalid_argument,
                                      "wait-channel timeout must be 1..750 milliseconds"));
    }
    protocol::native::NativePayloadWriter arguments;
    arguments.string(channel);
    arguments.u32(timeout_ms);
    auto reply = invoke_operation(WaitForSignal::description, std::move(arguments));
    if (!reply) {
        return std::unexpected(reply.error());
    }
    if (!reply->empty()) {
        return std::unexpected(channel_->operation_error(WaitForSignal::description,
                                                         TmuxErrorCode::protocol,
                                                         "excess wait-channel reply bytes"));
    }
    return {};
} catch (const std::length_error &error) {
    return std::unexpected(channel_->operation_error(
        WaitForSignal::description, TmuxErrorCode::invalid_argument, error.what()));
}
} // namespace tmux_cxx
