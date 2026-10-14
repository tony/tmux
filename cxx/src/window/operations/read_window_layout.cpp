#include <tmux_cxx/window/operations/read_window_layout.hpp>

#include "protocol/native/framing.hpp"
#include "server/state.hpp"

namespace tmux_cxx {
Result<WindowLayoutSnapshot> Server::window_layout(WindowId window_id) const {
    const auto entry = state_->windows.find(window_id);
    if (entry == state_->windows.end()) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "window no longer exists"});
    }
    const auto &window = entry->second;
    return WindowLayoutSnapshot{state_->server_instance, window.id, window.unzoomed_layout().dump(),
                                window.layout.dump(), window.revision};
}

ReadWindowLayout::Request ReadWindowLayout::read(protocol::native::NativePayloadReader &reader) {
    return {WindowId{reader.u64()}};
}

Result<ReadWindowLayout::Response> ReadWindowLayout::execute(Server &server, Request request) {
    return server.window_layout(request.window);
}

protocol::native::OperationReply ReadWindowLayout::write(Response response) {
    protocol::native::NativePayloadWriter reply;
    reply.string(response.server_instance);
    reply.u64(response.window.value);
    reply.string(response.layout);
    reply.string(response.visible_layout);
    reply.u64(response.revision);
    return std::move(reply.bytes);
}
} // namespace tmux_cxx
