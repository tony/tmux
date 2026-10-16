#pragma once

#include <tmux_cxx/hook/hook_table_snapshot.hpp>
#include <tmux_cxx/protocol/native/operation.hpp>

namespace tmux_cxx {
/** @copybrief tmux_cxx::Server::hooks
 * @ingroup hooks */
struct ReadHooks {
    /** @brief Select one local assignment table for inspection. */
    struct Request {
        HookOwner owner; ///< Explicit global table or live entity identity.
    };
    using Response = HookTableSnapshot; ///< Result of the shared server operation.
    static constexpr protocol::native::OperationDescription description{
        protocol::native::OperationId{68}, "hook.list", protocol::native::OperationEffect::query,
        protocol::native::capability_mask(protocol::native::Capability::hooks)};
    ///< Stable hook operation identity and required server capability.
    /** @brief Decode an assignment-table owner without resolving inherited bodies. */
    static Request read(protocol::native::NativePayloadReader &reader);
    /** @copybrief tmux_cxx::Server::hooks */
    static Result<Response> execute(Server &server, Request request);
    /** @brief Encode owner-qualified declarations and their copied local definitions. */
    static protocol::native::OperationReply write(Response response);
};
} // namespace tmux_cxx
