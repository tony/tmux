#include "connection/native_server_channel.hpp"
#include <tmux_cxx/wait_channel/operations/signal_wait_channel.hpp>

#include <stdexcept>

namespace tmux_cxx {
/** @copybrief tmux_cxx::ServerConnection::signal_wait_channel */
Result<void> ServerConnection::signal_wait_channel(std::string channel) try {
    protocol::native::NativePayloadWriter arguments;
    arguments.string(channel);
    auto reply = invoke_operation(SignalWaitChannel::description, std::move(arguments));
    if (!reply) {
        return std::unexpected(reply.error());
    }
    if (!reply->empty()) {
        return std::unexpected(channel_->operation_error(SignalWaitChannel::description,
                                                         TmuxErrorCode::protocol,
                                                         "excess signal-channel reply bytes"));
    }
    return {};
} catch (const std::length_error &error) {
    return std::unexpected(channel_->operation_error(
        SignalWaitChannel::description, TmuxErrorCode::invalid_argument, error.what()));
}
} // namespace tmux_cxx
