#pragma once

#include <tmux_cxx/hook/hook_owner.hpp>
#include <tmux_cxx/protocol/native/operation.hpp>

namespace tmux_cxx {
/** @copybrief tmux_cxx::Server::append_hook
 * @ingroup hooks */
struct AppendHook {
    /** @brief Select one owner and a body to append at its first free index. */
    struct Request {
        HookOwner owner;          ///< Explicit global table or live entity identity.
        std::string name;         ///< Supported canonical hook name.
        std::string command_text; ///< Command body parsed completely before appending.
    };
    using Response = std::uint32_t; ///< Result of the shared server operation.
    static constexpr protocol::native::OperationDescription description{
        protocol::native::OperationId{64}, "hook.append",
        protocol::native::OperationEffect::mutation,
        protocol::native::capability_mask(protocol::native::Capability::hooks)};
    ///< Stable hook operation identity and required server capability.
    /** @brief Decode an append request without selecting its eventual free index. */
    static Request read(protocol::native::NativePayloadReader &reader);
    /** @copybrief tmux_cxx::Server::append_hook */
    static Result<Response> execute(Server &server, Request request);
    /** @brief Encode the assigned sparse member index. */
    static protocol::native::OperationReply write(Response response);
};
} // namespace tmux_cxx
