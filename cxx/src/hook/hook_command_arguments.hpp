#pragma once

#include "commands/command_arguments.hpp"

#include <tmux_cxx/tmux_error.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace tmux_cxx {
/** @brief Retain stock scope flags and target text until command execution. */
struct HookCommandTarget {
    bool global = false; ///< Select global defaults unless a pane declaration selects its pane.
    bool window = false; ///< Select window scope when inspection has no named declaration.
    bool pane = false;   ///< Select pane scope where the declaration permits it.
    std::optional<std::string> text; ///< Exact entity identity or session-qualified target.
};
/** @brief Select a canonical declaration and an optional sparse array member. */
struct HookCommandName {
    std::string name; ///< Exact supported declaration name, validated at execution.
    std::optional<std::uint32_t> index; ///< Stock array index bounded by INT_MAX.
};
/** @brief Retain validated hook scope flags and the final target without resolving live state. */
HookCommandTarget read_hook_command_target(const commands::CommandArguments &arguments);
/** @brief Separate a literal hook name from its bounded optional array index. */
Result<HookCommandName> read_hook_command_name(std::string_view text);
} // namespace tmux_cxx
