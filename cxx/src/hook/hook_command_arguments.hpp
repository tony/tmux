#pragma once

#include <tmux_cxx/tmux_error.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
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
/** @brief Distinguish assignment flags from the smaller inspection grammar. */
enum class HookCommandKind { assignment, inspection };
/** @brief Retain validated flags and the first positional argument without resolving live state. */
struct HookCommandArguments {
    HookCommandTarget target; ///< Unresolved owner selection shared by both stock commands.
    bool append = false;  ///< Append unindexed bodies; indexed bodies still replace their member.
    bool unset = false;   ///< Remove a local override or indexed member.
    bool fire = false;    ///< Insert an existing hook, ignoring assignment flags and body text.
    std::size_t next = 0; ///< First positional argument after stock flag groups.
};
/** @brief Select a canonical declaration and an optional sparse array member. */
struct HookCommandName {
    std::string name; ///< Exact supported declaration name, validated at execution.
    std::optional<std::uint32_t> index; ///< Stock array index bounded by INT_MAX.
};
/** @brief Parse stock hook flags without resolving targets or changing assignments. */
Result<HookCommandArguments> read_hook_command_arguments(std::span<const std::string> arguments,
                                                         HookCommandKind kind);
/** @brief Separate a literal hook name from its bounded optional array index. */
Result<HookCommandName> read_hook_command_name(std::string_view text);
} // namespace tmux_cxx
