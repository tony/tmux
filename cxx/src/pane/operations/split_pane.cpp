#include <tmux_cxx/pane/operations/split_pane.hpp>

#include "hook/server_hook_events.hpp"
#include "pane/pane.hpp"
#include "protocol/native/framing.hpp"
#include "server/state.hpp"
#include "window/window_hooks.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace tmux_cxx {
Result<PaneSnapshot> Server::split_pane(PaneId target, PaneSplitOrientation orientation,
                                        std::string command, bool zoom_new_pane) {
    const auto target_pane = state_->panes.find(target);
    if (target_pane == state_->panes.end()) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "pane no longer exists"});
    }
    const auto window_entry = state_->windows.find(target_pane->second->window);
    if (window_entry == state_->windows.end()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::not_found, "pane's owning window no longer exists"});
    }
    if (command.empty() || command.find('\0') != command.npos ||
        (orientation != PaneSplitOrientation::left_right &&
         orientation != PaneSplitOrientation::top_bottom)) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "invalid pane split or command"});
    }
    auto &window = window_entry->second;
    auto candidate_layout = window.unzoomed_layout();
    const PaneId new_pane{state_->next_pane_identity++};
    auto candidate_order = window.pane_order;
    const auto target_position = std::ranges::find(candidate_order, target);
    if (target_position == candidate_order.end()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::protocol, "split target is absent from window pane order"});
    }
    candidate_order.insert(std::next(target_position), new_pane);
    if (auto split = candidate_layout.split(target, new_pane, orientation); !split) {
        return std::unexpected(split.error());
    }
    const auto previous_geometry = window.pane_geometries();
    std::optional<WindowZoom> candidate_zoom;
    if (zoom_new_pane) {
        candidate_zoom.emplace(WindowZoom{new_pane, std::move(candidate_layout)});
        candidate_layout = WindowLayout{new_pane, window.size};
    }
    const auto new_geometry = candidate_layout.pane(new_pane);
    if (!new_geometry) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::protocol, "split layout omitted the allocated pane"});
    }
    auto existing_geometry = window_pane_geometries(candidate_layout, candidate_zoom);
    std::erase_if(
        existing_geometry, /** @brief Exclude the new leaf until its program has started. */
        [new_pane](const PaneGeometry &geometry) { return geometry.pane == new_pane; });
    auto resized = state_->resize_pane_terminals(existing_geometry, previous_geometry);
    if (!resized) {
        return std::unexpected(resized.error());
    }
    Result<void> spawned;
    try {
        spawned = spawn_pane(new_pane, window.id, new_geometry->size, command);
    } catch (...) {
        try {
            (void)state_->restore_pane_terminal_sizes(previous_geometry);
        } catch (...) {
            // Preserve the spawn exception if best-effort restoration also throws.
        }
        throw;
    }
    if (!spawned) {
        if (auto restored = state_->restore_pane_terminal_sizes(previous_geometry); !restored) {
            return std::unexpected(restored.error());
        }
        return std::unexpected(spawned.error());
    }
    const bool was_zoomed = window.zoom.has_value();
    window.layout = std::move(candidate_layout);
    window.zoom = std::move(candidate_zoom);
    window.pane_order = std::move(candidate_order);
    if (was_zoomed)
        ServerHookEvents::record(*this, window_hooks::layout_changed, window.id);
    window.active = new_pane;
    window.revision = ++state_->revision;
    state_->commit_pane_copy_resizes(*resized);
    ServerHookEvents::record(*this, window_hooks::pane_changed, window.id);
    ServerHookEvents::record(*this, window_hooks::layout_changed, window.id);
    if (zoom_new_pane)
        ServerHookEvents::record(*this, window_hooks::layout_changed, window.id);
    return state_->pane_snapshot(window, *new_geometry);
}

SplitPane::Request SplitPane::read(protocol::native::NativePayloadReader &reader) {
    const auto pane = PaneId{reader.u64()};
    const auto orientation = reader.u16();
    if (orientation > std::to_underlying(PaneSplitOrientation::top_bottom)) {
        throw std::invalid_argument("invalid pane split orientation");
    }
    auto command = reader.string();
    const auto zoom = reader.finished() ? 0 : reader.u16();
    if (zoom > 1) {
        throw std::invalid_argument("invalid split-pane zoom flag");
    }
    return {pane, static_cast<PaneSplitOrientation>(orientation), std::move(command), zoom != 0};
}

Result<SplitPane::Response> SplitPane::execute(Server &server, Request request) {
    return server.split_pane(request.pane, request.orientation, std::move(request.command),
                             request.zoom_new_pane);
}

protocol::native::OperationReply SplitPane::write(Response response) {
    protocol::native::NativePayloadWriter reply;
    reply.pane(response);
    return std::move(reply.bytes);
}
} // namespace tmux_cxx
