#include "connection/native_server_channel.hpp"
#include <tmux_cxx/wait_channel/operations/unlock_wait_channel.hpp>

#include <stdexcept>

namespace tmux_cxx {
/** @copybrief tmux_cxx::ServerConnection::unlock_wait_channel */
Result<void> ServerConnection::unlock_wait_channel(std::string channel) try {
    protocol::native::NativePayloadWriter arguments;
    arguments.string(channel);
    auto reply = invoke_operation(UnlockWaitChannel::description, std::move(arguments));
    if (!reply) {
        return std::unexpected(reply.error());
    }
    if (!reply->empty()) {
        return std::unexpected(channel_->operation_error(UnlockWaitChannel::description,
                                                         TmuxErrorCode::protocol,
                                                         "excess unlock-channel reply bytes"));
    }
    return {};
} catch (const std::length_error &error) {
    return std::unexpected(channel_->operation_error(
        UnlockWaitChannel::description, TmuxErrorCode::invalid_argument, error.what()));
}
} // namespace tmux_cxx
