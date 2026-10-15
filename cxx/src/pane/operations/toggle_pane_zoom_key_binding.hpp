#pragma once

#include "key_table/key_binding.hpp"

#include <tmux_cxx/pane/operations/toggle_pane_zoom.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Bind prefix-z to zoom toggling for the invoking client's selected pane. */
struct TogglePaneZoomKeyBinding {
    static constexpr std::array operations{TogglePaneZoom::description.id};
    ///< Shared native prerequisites for this binding.
    static constexpr key_table::KeyBindingDescription description{
        "prefix", key_table::KeyCode{'z'}, "resize-pane",
        operations}; ///< Stock zoom key and shared operation dependency.
    /** @brief Toggle shared-window geometry and re-resolve retained terminal input. */
    static Result<key_table::KeyBindingEffect> execute(key_table::KeyBindingInvocation &invocation);
};
} // namespace tmux_cxx
