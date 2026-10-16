#pragma once

#include <tmux_cxx/hook/hook_owner.hpp>
#include <tmux_cxx/hook/hook_scope.hpp>

#include <concepts>
#include <cstddef>
#include <string_view>

namespace tmux_cxx {
/** @brief Test assignment scope without resolving the selected owner's lifetime. */
constexpr bool hook_owner_accepts_scope(HookOwner owner, HookScope scope) noexcept {
    return std::visit(
        /** @brief Preserve session defaults and the shared window defaults inherited by panes. */
        [scope](auto identity) {
            using Owner = decltype(identity);
            if constexpr (std::same_as<Owner, GlobalSessionHooks> ||
                          std::same_as<Owner, SessionHooks>)
                return scope == HookScope::session;
            else if constexpr (std::same_as<Owner, GlobalWindowHooks> ||
                               std::same_as<Owner, WindowHooks>)
                return scope == HookScope::window || scope == HookScope::pane;
            else
                return scope == HookScope::pane;
        },
        owner);
}

inline constexpr std::size_t hook_name_byte_limit = 128; ///< Maximum stored hook-name bytes.

/** @brief Accept bounded canonical hook names without custom option, array-index, or target syntax.
 */
constexpr bool valid_hook_name(std::string_view name) noexcept {
    if (name.empty() || name.size() > hook_name_byte_limit || name.front() < 'a' ||
        name.front() > 'z')
        return false;
    for (const char byte : name) {
        if (!((byte >= 'a' && byte <= 'z') || (byte >= '0' && byte <= '9') || byte == '-'))
            return false;
    }
    return true;
}

/** @brief Describe an entity-owned hook independently of mutable assignments or command execution.
 */
struct HookDescription {
    std::string_view name; ///< Canonical built-in name backed by static storage.
    HookScope scope;       ///< Assignment scope and effective inheritance chain.
};
} // namespace tmux_cxx
