#pragma once

#include <optional>
#include <tmux_cxx/protocol/native/operation.hpp>

namespace tmux_cxx {
/** @copybrief tmux_cxx::Server::bind_key
 * @ingroup keys */
struct BindKey {
    /** @brief Retain arguments until shared server execution. */
    struct Request {
        std::string table;               ///< Named table receiving the binding.
        std::string key;                 ///< Accepted key name normalized by shared parsing.
        std::string command_text;        ///< Complete command body validated before replacement.
        std::optional<std::string> note; ///< Optional description retained with this binding.
    };
    using Response = void; ///< Result of the shared server operation.
    /** @brief Stable native identity and required key-table capability. */
    static constexpr protocol::native::OperationDescription description{
        protocol::native::OperationId{69}, "key.bind", protocol::native::OperationEffect::mutation,
        protocol::native::capability_mask(protocol::native::Capability::key_tables)};
    /** @brief Decode owned arguments before any server effects. */
    static Request read(protocol::native::NativePayloadReader &reader);
    /** @copybrief tmux_cxx::Server::bind_key */
    static Result<Response> execute(Server &server, Request request);
    /** @brief Encode the completed shared server result. */
    static protocol::native::OperationReply write();
};
} // namespace tmux_cxx
