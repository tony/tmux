#pragma once

#include <tmux_cxx/protocol/tmux/protocol_profile.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <span>
#include <string>

namespace tmux_cxx {
/** @brief Select an explicit endpoint and borrow the invoking process's terminal descriptors. */
struct ClientProcessOptions {
    std::string socket_path; ///< Selected server; this process never starts or replaces it.
    protocol::tmux::TmuxProtocolProfile profile =
        protocol::tmux::modern_profile; ///< Explicit framing without release inference.
    int input_descriptor = 0;  ///< Borrowed terminal input, transferred through SCM_RIGHTS.
    int output_descriptor = 1; ///< Borrowed output for the same terminal device.
    int error_descriptor = 2;  ///< Borrowed destination for pre-attachment command diagnostics.
};

/** @brief Run one ordinary attachment until acknowledged exit, restoring borrowed terminal state.
 * @return Remote process status, or a local failure without undoing completed server effects.
 */
Result<int> run_client_process(const ClientProcessOptions &options,
                               std::span<const std::string> command);
} // namespace tmux_cxx
