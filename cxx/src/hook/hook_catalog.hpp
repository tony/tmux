#pragma once

#include "hook/hook_description.hpp"

#include <tmux_cxx/tmux_error.hpp>

#include <initializer_list>
#include <span>
#include <vector>

namespace tmux_cxx {
/** @brief Own validated hook declarations while leaving assignment and execution to their owners.
 */
class HookCatalog {
  public:
    /** @brief Represent an environment without declared hooks. */
    HookCatalog() = default;
    /** @brief Coalesce identical declarations and reject invalid or conflicting contributions.
     * @details Name strings require static lifetime; contributing arrays need not outlive the call.
     */
    static Result<HookCatalog>
    from_definitions(std::initializer_list<std::span<const HookDescription>> contributions);
    /** @brief Borrow an exact declaration until this catalog is assigned, moved, or destroyed. */
    const HookDescription *find(std::string_view name) const noexcept;
    /** @brief Borrow declarations in deterministic contribution order until this catalog changes.
     */
    std::span<const HookDescription> descriptions() const noexcept { return descriptions_; }

  private:
    std::vector<HookDescription>
        descriptions_; ///< Copied immutable declarations with static names.
};
} // namespace tmux_cxx
