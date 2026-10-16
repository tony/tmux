#pragma once

#include <tmux_cxx/hook/hook_owner.hpp>
#include <tmux_cxx/protocol/native/operation.hpp>

namespace tmux_cxx {
/** @copybrief tmux_cxx::Server::remove_hook_member
 * @ingroup hooks */
struct RemoveHookMember {
    /** @brief Select one member to remove while retaining the local override. */
    struct Request {
        HookOwner owner;     ///< Explicit global table or live entity identity.
        std::string name;    ///< Supported canonical hook name.
        std::uint32_t index; ///< Numeric member removed without restoring inheritance.
    };
    using Response = bool; ///< Result of the shared server operation.
    static constexpr protocol::native::OperationDescription description{
        protocol::native::OperationId{66}, "hook.remove_member",
        protocol::native::OperationEffect::mutation,
        protocol::native::capability_mask(protocol::native::Capability::hooks)};
    ///< Stable hook operation identity and required server capability.
    /** @brief Decode the local member selected for idempotent removal. */
    static Request read(protocol::native::NativePayloadReader &reader);
    /** @copybrief tmux_cxx::Server::remove_hook_member */
    static Result<Response> execute(Server &server, Request request);
    /** @brief Encode whether the selected local member existed. */
    static protocol::native::OperationReply write(Response response);
};
} // namespace tmux_cxx
