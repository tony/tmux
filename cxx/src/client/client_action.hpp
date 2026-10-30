#pragma once

#include <compare>
#include <string_view>

namespace tmux_cxx {
/** @brief Identify a client action independently of native wire operation numbers. */
struct ClientActionId {
    std::string_view value; ///< Stable entity/action spelling owned by its linked definition.
    /** @brief Compare declared action identities without equating them to command spellings. */
    auto operator<=>(const ClientActionId &) const = default;
};

/** @brief Describe the client-owned state changed by a declared action. */
enum class ClientActionEffect {
    prompt,   ///< Open an editor with a move-owned completion lease.
    departure ///< Request connection departure after ready command execution.
};

/** @brief Declare a linked client action without adding a wire codec or erased executor. */
struct ClientActionDescription {
    ClientActionId id;         ///< Stable identity referenced by command prerequisites.
    ClientActionEffect effect; ///< Client state owned by the action.
};
} // namespace tmux_cxx
