#include "connection/native_server_channel.hpp"
#include "window/window_zoom_native_codec.hpp"
#include <tmux_cxx/pane/operations/toggle_pane_zoom.hpp>

namespace tmux_cxx {
Result<WindowZoomSnapshot> ServerConnection::toggle_pane_zoom(PaneId pane) {
    protocol::native::NativePayloadWriter arguments;
    arguments.u64(pane.value);
    auto reply = channel_->invoke_operation(TogglePaneZoom::description, std::move(arguments));
    if (!reply) {
        return std::unexpected(reply.error());
    }
    try {
        protocol::native::NativePayloadReader reader(*reply);
        auto snapshot = read_window_zoom_snapshot(reader);
        if (snapshot.server_instance != channel_->observed_server_instance() ||
            (snapshot.pane && snapshot.pane != pane)) {
            throw std::invalid_argument("invalid toggled window zoom owner or target");
        }
        return snapshot;
    } catch (const std::invalid_argument &error) {
        return std::unexpected(channel_->operation_error(TogglePaneZoom::description,
                                                         TmuxErrorCode::protocol, error.what()));
    }
}
} // namespace tmux_cxx
