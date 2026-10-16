#pragma once

#include <tmux_cxx/hook/hook_owner.hpp>
#include <tmux_cxx/protocol/native/operation.hpp>

namespace tmux_cxx {
/** @copybrief tmux_cxx::Server::set_hook_member
 * @ingroup hooks */
struct SetHookMember {
    /** @brief Select one sparse member and its complete replacement body. */
    struct Request {
        HookOwner owner;          ///< Explicit global table or live entity identity.
        std::string name;         ///< Supported canonical hook name.
        std::uint32_t index;      ///< Numeric member replaced independently of other indices.
        std::string command_text; ///< Command body parsed completely before replacement.
    };
    using Response = void; ///< Result of the shared server operation.
    static constexpr protocol::native::OperationDescription description{
        protocol::native::OperationId{65}, "hook.set_member",
        protocol::native::OperationEffect::mutation,
        protocol::native::capability_mask(protocol::native::Capability::hooks)};
    ///< Stable hook operation identity and required server capability.
    /** @brief Decode a sparse member replacement before parsing its command body. */
    static Request read(protocol::native::NativePayloadReader &reader);
    /** @copybrief tmux_cxx::Server::set_hook_member */
    static Result<Response> execute(Server &server, Request request);
    /** @brief Encode successful member replacement without a result payload. */
    static protocol::native::OperationReply write();
};
} // namespace tmux_cxx
