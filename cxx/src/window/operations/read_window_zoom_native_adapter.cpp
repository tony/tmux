#include "connection/native_server_channel.hpp"
#include "window/window_zoom_native_codec.hpp"
#include <tmux_cxx/window/operations/read_window_zoom.hpp>

namespace tmux_cxx {
Result<WindowZoomSnapshot> ServerConnection::window_zoom(WindowId window) {
    protocol::native::NativePayloadWriter arguments;
    arguments.u64(window.value);
    auto reply = channel_->invoke_operation(ReadWindowZoom::description, std::move(arguments));
    if (!reply) {
        return std::unexpected(reply.error());
    }
    try {
        protocol::native::NativePayloadReader reader(*reply);
        auto snapshot = read_window_zoom_snapshot(reader);
        if (snapshot.server_instance != channel_->observed_server_instance() ||
            snapshot.window != window) {
            throw std::invalid_argument("invalid window zoom owner or target");
        }
        return snapshot;
    } catch (const std::invalid_argument &error) {
        return std::unexpected(channel_->operation_error(ReadWindowZoom::description,
                                                         TmuxErrorCode::protocol, error.what()));
    }
}
} // namespace tmux_cxx
