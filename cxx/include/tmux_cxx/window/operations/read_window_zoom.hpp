#pragma once

#include <tmux_cxx/protocol/native/operation.hpp>
#include <tmux_cxx/window/window_zoom_snapshot.hpp>

namespace tmux_cxx {
/** @copybrief tmux_cxx::ReadWindowZoom::execute
 * @ingroup windows */
struct ReadWindowZoom {
    /** @brief Identify the shared window whose zoom state is copied. */
    struct Request {
        WindowId window; ///< Live window resolved when the query executes.
    };
    using Response = WindowZoomSnapshot; ///< Copied owner-qualified zoom target and revision.
    /** @brief Stable wire identity, query effect, and required zoom capability. */
    static constexpr protocol::native::OperationDescription description{
        protocol::native::OperationId{54}, "window.zoom", protocol::native::OperationEffect::query,
        protocol::native::capability_mask(protocol::native::Capability::pane_zoom)};
    /** @brief Decode one window identity before observing server state. */
    static Request read(protocol::native::NativePayloadReader &reader);
    /** @copybrief tmux_cxx::Server::window_zoom */
    static Result<Response> execute(Server &server, Request request);
    /** @brief Encode copied zoom state without exposing the saved partition. */
    static protocol::native::OperationReply write(Response response);
};
} // namespace tmux_cxx
