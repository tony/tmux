#pragma once

#include <tmux_cxx/identity.hpp>

#include <string>

namespace tmux_cxx {
/** @brief Copy a shared window's complete and displayed partitions in tmux layout syntax.
 * @ingroup windows */
struct WindowLayoutSnapshot {
    /** @brief Server instance owning this window identity. */
    std::string server_instance;
    /** @brief Shared window whose partitions were copied. */
    WindowId window;
    /** @brief Complete partition, including every pane hidden by zoom. */
    std::string layout;
    /** @brief Currently displayed partition, containing only the fullscreen pane during zoom. */
    std::string visible_layout;
    /** @brief Shared window revision establishing these partitions. */
    std::uint64_t revision;
};
} // namespace tmux_cxx
