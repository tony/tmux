#include <tmux_cxx/pane/operations/resize_pane_to.hpp>

#include "hook/server_hook_events.hpp"
#include "pane/pane.hpp"
#include "protocol/native/framing.hpp"
#include "server/state.hpp"
#include "window/window_hooks.hpp"

#include <stdexcept>

namespace tmux_cxx {
Result<PaneSnapshot> Server::resize_pane_to(PaneId pane_id, std::optional<std::uint32_t> columns,
                                            std::optional<std::uint32_t> rows) {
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
    auto candidate = window.unzoomed_layout();
    const auto changed = candidate.resize_pane_to(pane_id, columns, rows);
    if (!changed) {
        return std::unexpected(changed.error());
    }
    const bool was_zoomed = window.zoom.has_value();
    const bool column_border =
        columns && candidate.has_pane_border(pane_id, PaneResizeDirection::left);
    const bool row_border = rows && candidate.has_pane_border(pane_id, PaneResizeDirection::up);
    if (*changed || window.zoom) {
        auto resized = state_->resize_pane_terminals(candidate.panes(), window.pane_geometries());
        if (!resized) {
            return std::unexpected(resized.error());
        }
        window.layout = std::move(candidate);
        window.zoom.reset();
        window.revision = ++state_->revision;
        state_->commit_pane_copy_resizes(*resized);
    }
    if (was_zoomed)
        ServerHookEvents::record(*this, window_hooks::layout_changed, window.id);
    if (column_border)
        ServerHookEvents::record(*this, window_hooks::layout_changed, window.id);
    if (row_border)
        ServerHookEvents::record(*this, window_hooks::layout_changed, window.id);
    return state_->pane_snapshot(window, *window.pane_geometry(pane_id));
}

ResizePaneTo::Request ResizePaneTo::read(protocol::native::NativePayloadReader &reader) {
    const auto pane = PaneId{reader.u64()};
    const auto presence = reader.u16();
    if ((presence & ~std::uint16_t{3}) != 0) {
        throw std::invalid_argument("invalid absolute pane dimension presence mask");
    }
    const auto columns = (presence & 1U) != 0 ? std::optional{reader.u32()} : std::nullopt;
    const auto rows = (presence & 2U) != 0 ? std::optional{reader.u32()} : std::nullopt;
    return {pane, columns, rows};
}

Result<ResizePaneTo::Response> ResizePaneTo::execute(Server &server, Request request) {
    return server.resize_pane_to(request.pane, request.columns, request.rows);
}

protocol::native::OperationReply ResizePaneTo::write(Response response) {
    protocol::native::NativePayloadWriter reply;
    reply.pane(response);
    return std::move(reply.bytes);
}
} // namespace tmux_cxx
