#pragma once

#include <string>
#include <vector>

namespace tmux_cxx {
/** @brief Copy a validated command's canonical name and decoded arguments without executable state.
 * @ingroup hooks */
struct CommandSnapshot {
    /** @brief Canonical command name after alias resolution. */
    std::string name;
    /** @brief Exact argument bytes, excluding the command name. */
    std::vector<std::string> arguments;
    /** @brief Compare command spelling and argument bytes independently of their execution history.
     */
    bool operator==(const CommandSnapshot &) const = default;
};
} // namespace tmux_cxx
