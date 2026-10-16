#pragma once

#include <tmux_cxx/protocol/native/operation.hpp>
#include <tmux_cxx/window/window_snapshot.hpp>

namespace tmux_cxx {
/** @brief Declare next named-layout selection for one shared window.
 * @ingroup windows */
struct NextLayout {
    /** @brief Retain the shared window identity resolved when cycling executes. */
    struct Request {
        WindowId window; ///< Shared owner of pane order and the last named layout choice.
    };
    using Response = WindowSnapshot; ///< Copied window state after named-layout selection.
    static constexpr protocol::native::OperationDescription description{
        protocol::native::OperationId{50}, "window.next_layout",
        protocol::native::OperationEffect::mutation,
        protocol::native::capability_mask(protocol::native::Capability::pane_layout)};
    ///< Stable native identity and declared layout capability.
    /** @brief Decode the shared window identity before layout effects. */
    static Request read(protocol::native::NativePayloadReader &reader);
    /** @copybrief tmux_cxx::Server::next_layout */
    static Result<Response> execute(Server &server, Request request);
    /** @brief Encode the resulting shared-window snapshot. */
    static protocol::native::OperationReply write(Response response);
};
} // namespace tmux_cxx
