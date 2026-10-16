#pragma once

#include <tmux_cxx/hook/hook_owner.hpp>
#include <tmux_cxx/protocol/native/operation.hpp>

namespace tmux_cxx {
/** @copybrief tmux_cxx::Server::unset_hook
 * @ingroup hooks */
struct UnsetHook {
    /** @brief Select one local override whose removal restores inheritance. */
    struct Request {
        HookOwner owner;  ///< Explicit global table or live entity identity.
        std::string name; ///< Supported canonical hook name.
    };
    using Response = bool; ///< Result of the shared server operation.
    static constexpr protocol::native::OperationDescription description{
        protocol::native::OperationId{67}, "hook.unset",
        protocol::native::OperationEffect::mutation,
        protocol::native::capability_mask(protocol::native::Capability::hooks)};
    ///< Stable hook operation identity and required server capability.
    /** @brief Decode the owner and hook whose local override will be removed. */
    static Request read(protocol::native::NativePayloadReader &reader);
    /** @copybrief tmux_cxx::Server::unset_hook */
    static Result<Response> execute(Server &server, Request request);
    /** @brief Encode whether a local override existed before removal. */
    static protocol::native::OperationReply write(Response response);
};
} // namespace tmux_cxx
