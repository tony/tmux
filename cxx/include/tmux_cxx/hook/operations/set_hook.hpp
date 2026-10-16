#pragma once

#include <tmux_cxx/hook/hook_owner.hpp>
#include <tmux_cxx/protocol/native/operation.hpp>

#include <optional>

namespace tmux_cxx {
/** @copybrief tmux_cxx::Server::set_hook
 * @ingroup hooks */
struct SetHook {
    /** @brief Select one owner and a complete replacement hook body. */
    struct Request {
        HookOwner owner;                         ///< Explicit global table or live entity identity.
        std::string name;                        ///< Supported canonical hook name.
        std::optional<std::string> command_text; ///< Absent text creates an empty override; empty
                                                 ///< text creates an empty indexed body.
    };
    using Response = void; ///< Result of the shared server operation.
    static constexpr protocol::native::OperationDescription description{
        protocol::native::OperationId{63}, "hook.set", protocol::native::OperationEffect::mutation,
        protocol::native::capability_mask(protocol::native::Capability::hooks)};
    ///< Stable hook operation identity and required server capability.
    /** @brief Decode a whole-hook replacement and validate its command-body presence flag. */
    static Request read(protocol::native::NativePayloadReader &reader);
    /** @copybrief tmux_cxx::Server::set_hook */
    static Result<Response> execute(Server &server, Request request);
    /** @brief Encode successful replacement without a result payload. */
    static protocol::native::OperationReply write();
};
} // namespace tmux_cxx
