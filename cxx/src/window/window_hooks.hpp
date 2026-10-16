#pragma once

#include "hook/hook_description.hpp"

#include <array>

/** @brief Declare hooks owned by shared windows across their session memberships. */
namespace tmux_cxx::window_hooks {
inline constexpr HookDescription layout_changed{"window-layout-changed", HookScope::window};
///< Committed shared-window layout change.
inline constexpr HookDescription pane_changed{"window-pane-changed", HookScope::window};
///< Change of the active pane shared by linked sessions.
inline constexpr HookDescription renamed{"window-renamed", HookScope::window};
///< Shared window name change.
inline constexpr HookDescription resized{"window-resized", HookScope::window};
///< Committed shared program-size change.
inline constexpr std::array descriptions{layout_changed, pane_changed, renamed, resized};
///< Entity-contributed declarations independent of session membership.
} // namespace tmux_cxx::window_hooks
