#pragma once

#include <tmux_cxx/protocol/native/operation.hpp>
#include <tmux_cxx/session/session_window_selection_snapshot.hpp>

namespace tmux_cxx {
/** @brief Declare an effect-free observation of session-owned membership selection.
 * @ingroup sessions */
struct ReadSessionWindowSelection {
    /** @brief Identify the live session whose membership selection is observed. */
    struct Request {
        SessionId session; ///< Session resolved during query execution.
    };
    using Response =
        SessionWindowSelectionSnapshot; ///< Materialized current and previous memberships.
    static constexpr protocol::native::OperationDescription description{
        protocol::native::OperationId{57}, "session.window_selection",
        protocol::native::OperationEffect::query,
        protocol::native::capability_mask(protocol::native::Capability::window_links)};
    ///< Stable query identity and required topology capability.
    /** @brief Decode the owning session identity without resolving server state. */
    static Request read(protocol::native::NativePayloadReader &reader);
    /** @copybrief tmux_cxx::Server::session_window_selection */
    static Result<Response> execute(Server &server, Request request);
    /** @brief Encode owner identity and optional previous membership without changing existing
     * snapshots. */
    static protocol::native::OperationReply write(Response response);
};
} // namespace tmux_cxx
