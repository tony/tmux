#pragma once

#include <tmux_cxx/key_table/key_tables_snapshot.hpp>
#include <tmux_cxx/protocol/native/operation.hpp>

namespace tmux_cxx {
/** @copybrief tmux_cxx::Server::key_tables
 * @ingroup keys */
struct ReadKeyTables {
    /** @brief Read all currently named key tables without selecting an owner. */
    struct Request {};
    using Response = KeyTablesSnapshot; ///< Result of the shared server operation.
    /** @brief Stable native identity and required key-table capability. */
    static constexpr protocol::native::OperationDescription description{
        protocol::native::OperationId{72}, "key_table.list",
        protocol::native::OperationEffect::query,
        protocol::native::capability_mask(protocol::native::Capability::key_tables)};
    /** @brief Decode owned arguments before any server effects. */
    static Request read(protocol::native::NativePayloadReader &reader);
    /** @copybrief tmux_cxx::Server::key_tables */
    static Result<Response> execute(Server &server, Request request);
    /** @brief Encode the completed shared server result. */
    static protocol::native::OperationReply write(Response response);
};
} // namespace tmux_cxx
