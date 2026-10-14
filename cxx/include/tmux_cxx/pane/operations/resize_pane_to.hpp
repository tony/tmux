#pragma once

#include <tmux_cxx/pane/pane_snapshot.hpp>
#include <tmux_cxx/protocol/native/operation.hpp>

#include <optional>

namespace tmux_cxx {
/** @brief Describe pane.resize_to and its stable native identity. */
struct ResizePaneTo {
    /** @brief Identify a pane and at least one positive absolute interior dimension. */
    struct Request {
        PaneId pane;                          ///< Target pane in a shared window.
        std::optional<std::uint32_t> columns; ///< Requested columns; absent preserves that axis.
        std::optional<std::uint32_t> rows;    ///< Requested rows; absent preserves that axis.
    };
    using Response = PaneSnapshot; ///< Copied target geometry and committed window revision.
    static constexpr protocol::native::OperationDescription description{
        protocol::native::OperationId{52}, "pane.resize_to",
        protocol::native::OperationEffect::mutation,
        protocol::native::capability_mask(
            protocol::native::Capability::pane_layout)}; ///< Stable identity and requirements.
    /** @brief Decode a target and closed dimension presence mask before effects. */
    static Request read(protocol::native::NativePayloadReader &reader);
    /** @copybrief tmux_cxx::Server::resize_pane_to */
    static Result<Response> execute(Server &server, Request request);
    /** @brief Encode the target pane's committed geometry without exposing layout ownership. */
    static protocol::native::OperationReply write(Response response);
};
} // namespace tmux_cxx
