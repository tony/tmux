#pragma once

#include <cstdint>

namespace tmux_cxx {
/** @brief Declare the entity chain that owns a built-in hook's assignments.
 * @ingroup hooks */
enum class HookScope : std::uint8_t {
    session, ///< Local session followed by global session defaults.
    window,  ///< Shared window followed by global window defaults.
    pane     ///< Pane, shared window, then global window defaults.
};
} // namespace tmux_cxx
