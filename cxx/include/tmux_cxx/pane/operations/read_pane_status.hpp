#pragma once

#include <tmux_cxx/pane/pane_status_snapshot.hpp>
#include <tmux_cxx/protocol/native/operation.hpp>

namespace tmux_cxx {
/** @brief Describe pane.status and its stable native query identity. */
struct ReadPaneStatus {
    /** @brief Identify the pane whose retained terminal and completed-program facts are copied. */
    struct Request {
        PaneId pane; ///< Live pane resolved when the query executes.
    };
    using Response =
        PaneStatusSnapshot; ///< Copied owner-qualified history and completed-program facts.
    /** @brief Stable wire identity, query effect, and required terminal capability. */
    static constexpr protocol::native::OperationDescription description{
        protocol::native::OperationId{56}, "pane.status", protocol::native::OperationEffect::query,
        protocol::native::capability_mask(protocol::native::Capability::pane_terminal_text)};
    /** @brief Decode one pane identity before observing server state. */
    static Request read(protocol::native::NativePayloadReader &reader);
    /** @copybrief tmux_cxx::Server::pane_status */
    static Result<Response> execute(Server &server, Request request);
    /** @brief Encode copied history allocation and completed-program facts in their independent
     * reply schema. */
    static protocol::native::OperationReply write(Response response);
};
} // namespace tmux_cxx
