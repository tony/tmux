#pragma once

#include "client/server_startup.hpp"

#include <tmux_cxx/protocol/tmux/protocol_profile.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <span>
#include <string>

namespace tmux_cxx {
/** @brief Select an endpoint and startup policy while borrowing process descriptors. */
struct ClientProcessOptions {
    ServerEndpoint endpoint; ///< Selected explicit or private default socket namespace.
    protocol::tmux::TmuxProtocolProfile profile =
        protocol::tmux::modern_profile; ///< Explicit framing without release inference.
    int input_descriptor = 0;  ///< Borrowed terminal input, transferred through SCM_RIGHTS.
    int output_descriptor = 1; ///< Borrowed output for the same terminal device.
    int error_descriptor = 2;  ///< Borrowed destination for pre-attachment command diagnostics.
    ServerStartPolicy start_policy = ServerStartPolicy::never; ///< Explicit launch authorization.
};

/** @brief Run one ordinary attachment until acknowledged exit, restoring borrowed terminal state.
 * @return Remote process status, or a local failure without undoing completed server effects.
 */
Result<int> run_client_process(const ClientProcessOptions &options,
                               std::span<const std::string> command);
} // namespace tmux_cxx
