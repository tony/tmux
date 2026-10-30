#pragma once

#include <tmux_cxx/hook/hook_diagnostics_snapshot.hpp>
#include <tmux_cxx/protocol/native/operation.hpp>

namespace tmux_cxx {
/** @copybrief tmux_cxx::Server::hook_diagnostics
 * @ingroup hooks */
struct ReadHookDiagnostics {
    using Request = std::monostate; ///< Inspect this server without selecting live entities.
    using Response = HookDiagnosticsSnapshot; ///< Owned failures and cumulative omitted count.
    static constexpr protocol::native::OperationDescription description{
        protocol::native::OperationId{74}, "hook.diagnostics",
        protocol::native::OperationEffect::query,
        protocol::native::capability_mask(protocol::native::Capability::hook_diagnostics)};
    ///< Stable query identity and independently negotiated diagnostic support.
    /** @brief Accept an empty inspection request; the operation catalog rejects trailing bytes. */
    static Request read(protocol::native::NativePayloadReader &reader);
    /** @copybrief tmux_cxx::Server::hook_diagnostics */
    static Result<Response> execute(Server &server, Request request);
    /** @brief Encode copied hook failures without converting them into request failures. */
    static protocol::native::OperationReply write(Response response);
};
} // namespace tmux_cxx
