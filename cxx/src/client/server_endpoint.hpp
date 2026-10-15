#pragma once

#include <tmux_cxx/tmux_error.hpp>

#include <optional>
#include <string>
#include <string_view>

namespace tmux_cxx {
/** @brief Distinguish caller-selected sockets from the private C++ default namespace. */
enum class ServerEndpointOrigin { explicit_path, default_path };

/** @brief Carry endpoint selection without implying wire profile or permission to start a daemon.
 */
struct ServerEndpoint {
    std::string socket_path; ///< Stock socket path; native and startup-lock paths append suffixes.
    ServerEndpointOrigin origin =
        ServerEndpointOrigin::explicit_path; ///< Namespace ownership rule.
};

/** @brief Resolve an explicit path or TMUX_CXX_TMPDIR default without filesystem effects.
 * @return Reject paths that cannot also accommodate the native socket and startup lock.
 */
Result<ServerEndpoint> resolve_server_endpoint(std::optional<std::string_view> requested);
} // namespace tmux_cxx
