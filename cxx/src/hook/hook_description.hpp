#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace tmux_cxx {
inline constexpr std::size_t hook_name_byte_limit = 128; ///< Maximum stored hook-name bytes.

/** @brief Declare the entity chain that owns a built-in hook's assignments. */
enum class HookScope : std::uint8_t {
    session, ///< Local session followed by global session defaults.
    window,  ///< Shared window followed by global window defaults.
    pane     ///< Pane, shared window, then global window defaults.
};

/** @brief Describe an entity-owned hook independently of mutable assignments or command execution.
 */
struct HookDescription {
    std::string_view name; ///< Canonical built-in name backed by static storage.
    HookScope scope;       ///< Assignment scope and effective inheritance chain.
};
} // namespace tmux_cxx
