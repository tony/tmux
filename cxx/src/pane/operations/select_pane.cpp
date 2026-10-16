#include <tmux_cxx/pane/operations/select_pane.hpp>

#include "hook/server_hook_events.hpp"
#include "pane/pane.hpp"
#include "protocol/native/framing.hpp"
#include "server/state.hpp"
#include "window/window_hooks.hpp"

#include <stdexcept>

namespace tmux_cxx {
Result<PaneSnapshot> Server::select_pane(PaneId pane_id, bool preserve_zoom) {
    const auto pane = state_->panes.find(pane_id);
    if (pane == state_->panes.end()) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "pane no longer exists"});
    }
    const auto window_entry = state_->windows.find(pane->second->window);
    if (window_entry == state_->windows.end()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::not_found, "pane's owning window no longer exists"});
    }
    auto &window = window_entry->second;
    const auto geometry = window.pane_geometry(pane_id);
    if (!geometry) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::not_found, "pane is absent from its owning window layout"});
    }
    if (window.active != pane_id) {
        const bool was_zoomed = window.zoom.has_value();
        if (window.zoom) {
            auto candidate =
                preserve_zoom ? WindowLayout{pane_id, window.size} : window.zoom->saved_layout;
            std::optional<WindowZoom> candidate_zoom;
            if (preserve_zoom) {
                candidate_zoom.emplace(WindowZoom{pane_id, window.zoom->saved_layout});
            }
            const auto previous_geometry = window.pane_geometries();
            const auto candidate_geometry = window_pane_geometries(candidate, candidate_zoom);
            auto resized = state_->resize_pane_terminals(candidate_geometry, previous_geometry);
            if (!resized) {
                return std::unexpected(resized.error());
            }
            window.layout = std::move(candidate);
            window.zoom = std::move(candidate_zoom);
            state_->commit_pane_copy_resizes(*resized);
            ServerHookEvents::record(*this, window_hooks::layout_changed, window.id);
        }
        window.active = pane_id;
        window.revision = ++state_->revision;
        ServerHookEvents::record(*this, window_hooks::pane_changed, window.id);
        if (was_zoomed && preserve_zoom)
            ServerHookEvents::record(*this, window_hooks::layout_changed, window.id);
    }
    return state_->pane_snapshot(window, *window.pane_geometry(pane_id));
}

SelectPane::Request SelectPane::read(protocol::native::NativePayloadReader &reader) {
    const auto pane = PaneId{reader.u64()};
    const auto preserve = reader.finished() ? 0 : reader.u16();
    if (preserve > 1) {
        throw std::invalid_argument("invalid pane selection zoom-preservation flag");
    }
    return {pane, preserve != 0};
}

Result<SelectPane::Response> SelectPane::execute(Server &server, Request request) {
    return server.select_pane(request.pane, request.preserve_zoom);
}

protocol::native::OperationReply SelectPane::write(Response response) {
    protocol::native::NativePayloadWriter reply;
    reply.pane(response);
    return std::move(reply.bytes);
}
} // namespace tmux_cxx
