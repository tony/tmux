#pragma once

#include "key_table/key_binding.hpp"

#include <array>

namespace tmux_cxx {
/** @brief Bind prefix-z to zoom toggling for the invoking client's selected pane. */
struct TogglePaneZoomKeyBinding {
    static constexpr std::array<std::string_view, 1> arguments{"-Z"};
    ///< Stock zoom-toggle flag.
    static constexpr key_table::KeyBindingDescription description{
        "prefix", key_table::KeyCode{'z'}, "resize-pane",
        arguments}; ///< Canonical command toggles the selected pane's shared-window zoom.
};
} // namespace tmux_cxx
