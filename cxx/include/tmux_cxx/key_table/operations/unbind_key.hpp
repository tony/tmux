#pragma once

#include <tmux_cxx/protocol/native/operation.hpp>

namespace tmux_cxx {
/** @copybrief tmux_cxx::Server::unbind_key
 * @ingroup keys */
struct UnbindKey {
    /** @brief Retain arguments until shared server execution. */
    struct Request {
        std::string table; ///< Named table containing the binding.
        std::string key;   ///< Accepted key name normalized by shared parsing.
    };
    using Response = bool; ///< Result of the shared server operation.
    /** @brief Stable native identity and required key-table capability. */
    static constexpr protocol::native::OperationDescription description{
        protocol::native::OperationId{70}, "key.unbind",
        protocol::native::OperationEffect::mutation,
        protocol::native::capability_mask(protocol::native::Capability::key_tables)};
    /** @brief Decode owned arguments before any server effects. */
    static Request read(protocol::native::NativePayloadReader &reader);
    /** @copybrief tmux_cxx::Server::unbind_key */
    static Result<Response> execute(Server &server, Request request);
    /** @brief Encode the completed shared server result. */
    static protocol::native::OperationReply write(Response response);
};
} // namespace tmux_cxx
