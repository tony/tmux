#include "connection/native_server_channel.hpp"
#include <tmux_cxx/window/operations/next_layout.hpp>

#include <stdexcept>
#include <utility>

namespace tmux_cxx {
Result<WindowSnapshot> ServerConnection::next_layout(WindowId window) {
    protocol::native::NativePayloadWriter arguments;
    arguments.u64(window.value);
    auto reply = channel_->invoke_operation(NextLayout::description, std::move(arguments));
    if (!reply) {
        return std::unexpected(reply.error());
    }
    try {
        protocol::native::NativePayloadReader reader(*reply);
        auto snapshot = reader.window();
        reader.require_end();
        return snapshot;
    } catch (const std::exception &error) {
        return std::unexpected(channel_->operation_error(NextLayout::description,
                                                         TmuxErrorCode::protocol, error.what()));
    }
}
} // namespace tmux_cxx
