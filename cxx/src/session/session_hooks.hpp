#pragma once

#include "hook/hook_description.hpp"

#include <array>

/** @brief Declare hooks owned by a session and inherited from global session defaults. */
namespace tmux_cxx::session_hooks {
inline constexpr HookDescription created{"session-created", HookScope::session};
///< Session creation, resolved through session-local assignments and global defaults.
inline constexpr HookDescription closed{"session-closed", HookScope::session};
///< Session removal, retaining captured facts independently of its later execution target.
inline constexpr HookDescription renamed{"session-renamed", HookScope::session};
///< Committed session name change.
inline constexpr HookDescription window_changed{"session-window-changed", HookScope::session};
///< Change of a session's selected window membership.
inline constexpr std::array descriptions{created, closed, renamed, window_changed};
///< Entity-contributed declarations in stable discovery order.
} // namespace tmux_cxx::session_hooks
