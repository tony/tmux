#pragma once

#include <tmux_cxx/client/client_snapshot.hpp>
#include <tmux_cxx/protocol/native/operation.hpp>

namespace tmux_cxx {
/** @copybrief tmux_cxx::Server::select_client_key_table
 * @ingroup clients */
struct SelectClientKeyTable {
    /** @brief Retain arguments until shared server execution. */
    struct Request {
        ClientId client;   ///< Live attached client receiving the table selection.
        std::string table; ///< Existing named table retained by the client.
    };
    using Response = void; ///< Result of the shared server operation.
    /** @brief Stable native identity and required key-table capability. */
    static constexpr protocol::native::OperationDescription description{
        protocol::native::OperationId{73}, "client.select_key_table",
        protocol::native::OperationEffect::mutation,
        protocol::native::capability_mask(protocol::native::Capability::key_tables)};
    /** @brief Decode owned arguments before any server effects. */
    static Request read(protocol::native::NativePayloadReader &reader);
    /** @copybrief tmux_cxx::Server::select_client_key_table */
    static Result<Response> execute(Server &server, Request request);
    /** @brief Encode the completed shared server result. */
    static protocol::native::OperationReply write();
};
} // namespace tmux_cxx
