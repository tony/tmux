#pragma once

#include "client/server_endpoint.hpp"
#include "client/server_startup.hpp"

#include <tmux_cxx/protocol/tmux/protocol_profile.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <span>
#include <string>
#include <string_view>

namespace tmux_cxx::cli {
/** @brief Own leading endpoint options while borrowing the caller's remaining action arguments. */
struct ClientOptions {
    ServerEndpoint endpoint; ///< Explicit endpoint or private default namespace, without effects.
    protocol::tmux::TmuxProtocolProfile profile =
        protocol::tmux::modern_profile; ///< Selected framing without release inference.
    std::span<const std::string_view>
        arguments; ///< Action spelling and operands retained in the caller's input array.
    ServerStartPolicy start_policy = ServerStartPolicy::if_absent; ///< Caller-owned launch limit.
};

/** @brief Read leading socket/profile options and reject malformed input before action dispatch. */
Result<ClientOptions> read_client_options(std::span<const std::string_view> arguments);
} // namespace tmux_cxx::cli
