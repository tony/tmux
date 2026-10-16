#pragma once

#include "commands/command_context.hpp"
#include "hook/hook_table.hpp"

#include <tmux_cxx/hook/hook_owner.hpp>

namespace tmux_cxx {
class Server;
/** @brief Resolve entity-owned assignments through live identities and declared hook scopes. */
class ServerHookTables {
  public:
    /** @brief Test declaration compatibility without resolving a selected owner's lifetime. */
    static bool accepts(HookOwner owner, HookScope scope) noexcept;
    /** @brief Borrow one live owner's table for inspection, independently of hook declarations. */
    static Result<const HookTable *> for_owner(const Server &server, HookOwner owner);
    /** @brief Validate a supported hook name and live scope-compatible owner before mutation. */
    static Result<HookTable *> for_hook(Server &server, HookOwner owner, std::string_view name);
    /** @brief Borrow a live assignment table after validating its hook scope.
     * @pre Use a catalog-owned declaration on the server thread.
     * @details The borrow ends when its entity or server is removed.
     */
    static Result<HookTable *> for_owner(Server &server, HookOwner owner,
                                         const HookDescription &description);
    /** @brief Borrow existing assignments without creating tables or extending entity lifetime. */
    static Result<const HookTable *> for_owner(const Server &server, HookOwner owner,
                                               const HookDescription &description);
    /** @brief Copy effective definitions after validating the complete target relationship.
     * @details Stale targets fail; targetless lookup reaches only global session assignments.
     */
    static Result<HookTable::Members> select(const Server &server,
                                             const HookDescription &description,
                                             std::optional<commands::CommandTarget> target);
};
} // namespace tmux_cxx
