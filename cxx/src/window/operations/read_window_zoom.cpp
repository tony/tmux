#include <tmux_cxx/window/operations/read_window_zoom.hpp>

#include "server/state.hpp"
#include "window/window_zoom_native_codec.hpp"

namespace tmux_cxx {
Result<WindowZoomSnapshot> Server::window_zoom(WindowId window_id) const {
    const auto entry = state_->windows.find(window_id);
    if (entry == state_->windows.end()) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "window no longer exists"});
    }
    const auto &window = entry->second;
    return WindowZoomSnapshot{state_->server_instance, window.id,
                              window.zoom ? std::optional{window.zoom->pane} : std::nullopt,
                              window.revision};
}

ReadWindowZoom::Request ReadWindowZoom::read(protocol::native::NativePayloadReader &reader) {
    return {WindowId{reader.u64()}};
}

Result<ReadWindowZoom::Response> ReadWindowZoom::execute(Server &server, Request request) {
    return server.window_zoom(request.window);
}

protocol::native::OperationReply ReadWindowZoom::write(Response response) {
    protocol::native::NativePayloadWriter reply;
    write_window_zoom_snapshot(reply, response);
    return std::move(reply.bytes);
}
} // namespace tmux_cxx
