#pragma once

#include <tmux_cxx/commands/command_snapshot.hpp>
#include <tmux_cxx/hook/hook_owner.hpp>
#include <tmux_cxx/hook/hook_scope.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace tmux_cxx {
/** @brief Copy one occupied array index, including an explicitly empty command body.
 * @ingroup hooks */
struct HookMemberSnapshot {
    /** @brief Sparse array index retained independently of vector position. */
    std::uint32_t index;
    /** @brief Validated commands in execution order. */
    std::vector<CommandSnapshot> commands;
    /** @brief Compare an occupied index and its command definitions. */
    bool operator==(const HookMemberSnapshot &) const = default;
};
/** @brief Describe one supported hook and its local override without resolving inheritance.
 * @ingroup hooks */
struct HookSnapshot {
    /** @brief Supported canonical hook name. */
    std::string name;
    /** @brief Declared inheritance chain, independent of the selected assignment owner. */
    HookScope scope;
    /** @brief Absence inherits; an empty vector suppresses inheritance; occupied indices sort
     * numerically. */
    std::optional<std::vector<HookMemberSnapshot>> members;
    /** @brief Compare local definitions while preserving absent and empty overrides. */
    bool operator==(const HookSnapshot &) const = default;
};
/** @brief Copy all supported declarations for one owner together with their local assignments.
 * @ingroup hooks */
struct HookTableSnapshot {
    /** @brief Server whose identities qualify this copied value. */
    std::string server_instance;
    /** @brief Global table or entity identity, without extending its lifetime. */
    HookOwner owner;
    /** @brief Scope-compatible declarations in catalog contribution order. */
    std::vector<HookSnapshot> hooks;
    /** @brief Compare owner-qualified declarations and local assignments. */
    bool operator==(const HookTableSnapshot &) const = default;
};
} // namespace tmux_cxx
