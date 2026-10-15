#pragma once

#include <tmux_cxx/protocol/tmux/protocol_profile.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <span>
#include <string>
#include <string_view>

namespace tmux_cxx::cli {
/** @brief Own leading endpoint options while borrowing the caller's remaining action arguments. */
struct ClientOptions {
    std::string socket_path; ///< Explicit endpoint; no daemon discovery or startup occurs.
    protocol::tmux::TmuxProtocolProfile profile =
        protocol::tmux::modern_profile; ///< Selected framing without release inference.
    std::span<const std::string_view>
        arguments; ///< Action spelling and operands retained in the caller's input array.
};

/** @brief Read leading socket/profile options and reject malformed input before action dispatch. */
Result<ClientOptions> read_client_options(std::span<const std::string_view> arguments);
} // namespace tmux_cxx::cli
