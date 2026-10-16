#pragma once

#include "hook/hook_description.hpp"

#include <array>

/** @brief Declare pane hooks inheriting through their shared window and its global defaults. */
namespace tmux_cxx::pane_hooks {
inline constexpr HookDescription mode_changed{"pane-mode-changed", HookScope::pane};
///< Pane mode transition; window assignments provide defaults until locally overridden.
inline constexpr std::array descriptions{mode_changed};
///< Entity-contributed declarations with pane/window inheritance.
} // namespace tmux_cxx::pane_hooks
