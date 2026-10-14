#pragma once

#include <tmux_cxx/protocol/native/operation.hpp>
#include <tmux_cxx/window/window_layout_snapshot.hpp>

namespace tmux_cxx {
/** @brief Describe window.layout and its stable native query identity. */
struct ReadWindowLayout {
    /** @brief Identify the shared window whose complete and displayed partitions are copied. */
    struct Request {
        WindowId window; ///< Live window resolved when the query executes.
    };
    using Response = WindowLayoutSnapshot; ///< Owned owner-qualified serialized partitions.
    /** @brief Stable wire identity, query effect, and required layout capability. */
    static constexpr protocol::native::OperationDescription description{
        protocol::native::OperationId{55}, "window.layout",
        protocol::native::OperationEffect::query,
        protocol::native::capability_mask(protocol::native::Capability::pane_layout)};
    /** @brief Decode one window identity before observing server state. */
    static Request read(protocol::native::NativePayloadReader &reader);
    /** @copybrief tmux_cxx::Server::window_layout */
    static Result<Response> execute(Server &server, Request request);
    /** @brief Encode copied complete and visible partitions without altering existing snapshot
     * schemas. */
    static protocol::native::OperationReply write(Response response);
};
} // namespace tmux_cxx
