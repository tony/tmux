#pragma once

#include <tmux_cxx/protocol/native/operation.hpp>
#include <tmux_cxx/server/startup_configuration_snapshot.hpp>

namespace tmux_cxx {
/** @brief Describe non-destructive observation of server-owned startup configuration.
 * @ingroup server */
struct ReadStartupConfiguration {
    /** @brief Observe the server's startup state without selecting another file. */
    struct Request {};
    using Response = StartupConfigurationSnapshot; ///< Owned progress and retained startup causes.
    static constexpr protocol::native::OperationDescription description{
        protocol::native::OperationId{62}, "server.startup_configuration",
        protocol::native::OperationEffect::query,
        protocol::native::capability_mask(protocol::native::Capability::startup_configuration)};
    ///< Stable startup-state query identity and required capability.
    /** @brief Accept an argument-free startup-state query. */
    static Request read(protocol::native::NativePayloadReader &reader);
    /** @copybrief tmux_cxx::Server::startup_configuration */
    static Result<Response> execute(Server &server, Request request);
    /** @brief Encode server ownership, phase, retained causes, and truncation evidence. */
    static protocol::native::OperationReply write(Response response);
};
} // namespace tmux_cxx
