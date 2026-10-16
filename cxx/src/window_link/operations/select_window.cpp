#include <tmux_cxx/window_link/operations/select_window.hpp>

#include "hook/server_hook_events.hpp"
#include "protocol/native/framing.hpp"
#include "server/state.hpp"
#include "session/session_hooks.hpp"
#include "window/window_size.hpp"

#include <algorithm>

namespace tmux_cxx {
Result<SessionSnapshot> Server::select_window(WindowLinkId window_link,
                                              std::optional<terminal::CellSize> size) {
    const auto link = state_->window_links.find(window_link);
    if (link == state_->window_links.end()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::not_found, "window membership no longer exists"});
    }
    if (size && !valid_window_size(*size))
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "invalid window selection dimensions"});
    auto &session = state_->sessions.at(link->second.session);
    if (session.current != window_link) {
        auto previous_windows = session.previous_windows;
        std::erase(previous_windows, window_link);
        previous_windows.insert(previous_windows.begin(), session.current);
        if (!size) {
            auto offered = LatestClientWindowSize::client_offer(*this, session.id);
            if (!offered)
                return std::unexpected(offered.error());
            size = *offered;
        }
        if (size) {
            if (auto resized =
                    LatestClientWindowSize::apply_to_window(*this, link->second.window, *size);
                !resized) {
                return std::unexpected(resized.error());
            }
        }
        session.previous_windows = std::move(previous_windows);
        session.current = window_link;
        session.revision = ++state_->revision;
        ServerHookEvents::record(*this, session_hooks::window_changed, session.id, session.name);
    }
    return state_->session_snapshot(session);
}
SelectWindow::Request SelectWindow::read(protocol::native::NativePayloadReader &reader) {
    return {WindowLinkId{reader.u64()}};
}
Result<SelectWindow::Response> SelectWindow::execute(Server &server, Request request) {
    return server.select_window(request.window_link, request.size);
}
protocol::native::OperationReply SelectWindow::write(Response response) {
    protocol::native::NativePayloadWriter reply;
    reply.session(response);
    return std::move(reply.bytes);
}
} // namespace tmux_cxx
