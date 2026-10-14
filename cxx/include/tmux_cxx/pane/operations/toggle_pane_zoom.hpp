#pragma once

#include <tmux_cxx/protocol/native/operation.hpp>
#include <tmux_cxx/window/window_zoom_snapshot.hpp>

namespace tmux_cxx {
/** @brief Describe pane.toggle_zoom and its stable native identity. */
struct TogglePaneZoom {
    /** @brief Identify a pane whose owning window toggles zoom. */
    struct Request {
        PaneId pane; ///< Target selected when entering zoom; ignored for selection when leaving.
    };
    using Response = WindowZoomSnapshot; ///< Copied owning-window zoom state after admission.
    /** @brief Stable wire identity, mutation effect, and required zoom capability. */
    static constexpr protocol::native::OperationDescription description{
        protocol::native::OperationId{53}, "pane.toggle_zoom",
        protocol::native::OperationEffect::mutation,
        protocol::native::capability_mask(protocol::native::Capability::pane_zoom)};
    /** @brief Decode one target pane before observing server state. */
    static Request read(protocol::native::NativePayloadReader &reader);
    /** @copybrief tmux_cxx::Server::toggle_pane_zoom */
    static Result<Response> execute(Server &server, Request request);
    /** @brief Encode copied zoom state without exposing the saved partition. */
    static protocol::native::OperationReply write(Response response);
};
} // namespace tmux_cxx
