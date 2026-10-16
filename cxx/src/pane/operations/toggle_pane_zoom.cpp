/*
 * Zoom lifecycle follows tmux window.c at
 * 81f88f8517c9fc5371b56cf117530c6b477c96ac.
 * Copyright (c) 2007 Nicholas Marriott <nicholas.marriott@gmail.com>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF MIND, USE, DATA OR PROFITS, WHETHER
 * IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING
 * OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

#include <tmux_cxx/pane/operations/toggle_pane_zoom.hpp>

#include "hook/server_hook_events.hpp"
#include "pane/pane.hpp"
#include "server/state.hpp"
#include "window/window_hooks.hpp"
#include "window/window_zoom_native_codec.hpp"

namespace tmux_cxx {
Result<WindowZoomSnapshot> Server::toggle_pane_zoom(PaneId pane_id) {
    const auto pane = state_->panes.find(pane_id);
    if (pane == state_->panes.end()) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "pane no longer exists"});
    }
    const auto entry = state_->windows.find(pane->second->window);
    if (entry == state_->windows.end()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::not_found, "pane's owning window no longer exists"});
    }
    auto &window = entry->second;
    if (!window.unzoomed_layout().pane(pane_id)) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::protocol, "zoom target is absent from its owning partition"});
    }
    if (!window.zoom && window.pane_order.size() == 1) {
        return window_zoom(window.id);
    }
    auto candidate = window.zoom ? window.zoom->saved_layout : WindowLayout{pane_id, window.size};
    std::optional<WindowZoom> candidate_zoom;
    if (!window.zoom) {
        candidate_zoom.emplace(WindowZoom{pane_id, window.layout});
    }
    const auto previous_geometry = window.pane_geometries();
    const auto candidate_geometry = window_pane_geometries(candidate, candidate_zoom);
    auto resized = state_->resize_pane_terminals(candidate_geometry, previous_geometry);
    if (!resized) {
        return std::unexpected(resized.error());
    }
    const auto active = window.zoom ? window.active : pane_id;
    const bool selection_changed = window.active != active;
    window.layout = std::move(candidate);
    window.zoom = std::move(candidate_zoom);
    window.active = active;
    window.revision = ++state_->revision;
    state_->commit_pane_copy_resizes(*resized);
    if (selection_changed)
        ServerHookEvents::record(*this, window_hooks::pane_changed, window.id);
    ServerHookEvents::record(*this, window_hooks::layout_changed, window.id);
    return window_zoom(window.id);
}

TogglePaneZoom::Request TogglePaneZoom::read(protocol::native::NativePayloadReader &reader) {
    return {PaneId{reader.u64()}};
}

Result<TogglePaneZoom::Response> TogglePaneZoom::execute(Server &server, Request request) {
    return server.toggle_pane_zoom(request.pane);
}

protocol::native::OperationReply TogglePaneZoom::write(Response response) {
    protocol::native::NativePayloadWriter reply;
    write_window_zoom_snapshot(reply, response);
    return std::move(reply.bytes);
}
} // namespace tmux_cxx
