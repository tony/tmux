#pragma once

#include "window/layout.hpp"

#include <optional>

namespace tmux_cxx {
/** @brief Retain the full partition while one pane occupies the visible window. */
struct WindowZoom {
    PaneId pane;               ///< Pane occupying the complete visible window.
    WindowLayout saved_layout; ///< Complete partition restored when zoom ends.
};

/** @brief Combine visible and saved geometry without treating hidden panes as removed members. */
std::vector<PaneGeometry> window_pane_geometries(const WindowLayout &visible,
                                                 const std::optional<WindowZoom> &zoom);
} // namespace tmux_cxx
