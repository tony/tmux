#pragma once

#include <tmux_cxx/identity.hpp>

#include <optional>
#include <string>

namespace tmux_cxx {
/** @brief Copy the server-owned zoom target of one shared window.
 * @ingroup windows */
struct WindowZoomSnapshot {
    /** @brief Server lifetime owning this window. */
    std::string server_instance;
    /** @brief Shared window whose visible partition was observed. */
    WindowId window;
    /** @brief Pane filling the visible window, absent when the full partition is visible. */
    std::optional<PaneId> pane;
    /** @brief Shared-window metadata revision that produced this zoom state. */
    std::uint64_t revision;
};
} // namespace tmux_cxx
