#pragma once

#include <cstddef>
#include <string>

namespace tmux_cxx {
inline constexpr std::size_t client_message_byte_limit = 4096; ///< Retained UTF-8 message bound.

/** @brief Own literal client feedback independently of pane output and terminal encoding. */
struct ClientMessage {
    std::string text; ///< Valid UTF-8 bounded by client_message_byte_limit.
};
} // namespace tmux_cxx
