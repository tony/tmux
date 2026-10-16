#include "hook/server_hook_tables.hpp"

#include "server/state.hpp"

#include <array>
#include <concepts>
#include <utility>

namespace tmux_cxx {
namespace {
/** @brief Resolve a scope-compatible table without creating entities or storing parent pointers.
 */
template <class State>
auto hook_owner_table(State &state, HookOwner owner, HookScope scope)
    -> Result<decltype(&state.global_session_hooks)> {
    using Table = decltype(&state.global_session_hooks);
    return std::visit(
        /** @brief Select the concrete live owner while preserving table constness. */
        [&](auto identity) -> Result<Table> {
            using Owner = decltype(identity);
            constexpr bool session =
                std::same_as<Owner, GlobalSessionHooks> || std::same_as<Owner, SessionId>;
            constexpr bool window =
                std::same_as<Owner, GlobalWindowHooks> || std::same_as<Owner, WindowId>;
            if ((session && scope != HookScope::session) ||
                (window && scope != HookScope::window && scope != HookScope::pane) ||
                (!session && !window && scope != HookScope::pane))
                return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                                 "hook cannot be assigned to this owner"});
            if constexpr (std::same_as<Owner, GlobalSessionHooks>) {
                return &state.global_session_hooks;
            } else if constexpr (std::same_as<Owner, GlobalWindowHooks>) {
                return &state.global_window_hooks;
            } else if constexpr (std::same_as<Owner, SessionId>) {
                const auto entry = state.sessions.find(identity);
                if (entry != state.sessions.end())
                    return &entry->second.hooks;
            } else if constexpr (std::same_as<Owner, WindowId>) {
                const auto entry = state.windows.find(identity);
                if (entry != state.windows.end())
                    return &entry->second.hooks;
            } else {
                const auto entry = state.panes.find(identity);
                if (entry != state.panes.end())
                    return &entry->second->hooks;
            }
            return std::unexpected(
                TmuxError{TmuxErrorCode::not_found, "hook owner no longer exists"});
        },
        owner);
}
} // namespace

Result<HookTable *> ServerHookTables::for_owner(Server &server, HookOwner owner,
                                                const HookDescription &description) {
    return hook_owner_table(*server.state_, owner, description.scope);
}

Result<const HookTable *> ServerHookTables::for_owner(const Server &server, HookOwner owner,
                                                      const HookDescription &description) {
    return hook_owner_table(std::as_const(*server.state_), owner, description.scope);
}

Result<HookTable::Members> ServerHookTables::select(const Server &server,
                                                    const HookDescription &description,
                                                    std::optional<commands::CommandTarget> target) {
    if (target) {
        const auto live = commands::command_target_is_live(server, *target);
        if (!live)
            return std::unexpected(live.error());
        if (!*live)
            return std::unexpected(
                TmuxError{TmuxErrorCode::not_found, "hook target relationship no longer exists"});
    }
    const auto &state = *server.state_;
    std::array<const HookTable *, 3> owners{};
    switch (description.scope) {
    case HookScope::session:
        owners = {target ? &state.sessions.at(target->session).hooks : nullptr,
                  &state.global_session_hooks, nullptr};
        break;
    case HookScope::window:
        if (target)
            owners = {&state.windows.at(target->window).hooks, &state.global_window_hooks, nullptr};
        break;
    case HookScope::pane:
        if (target)
            owners = {&state.panes.at(target->pane)->hooks, &state.windows.at(target->window).hooks,
                      &state.global_window_hooks};
        break;
    default:
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument, "invalid hook scope"});
    }
    for (const auto *owner : owners) {
        if (owner) {
            if (const auto *members = owner->local(description.name))
                return *members;
        }
    }
    return HookTable::Members{};
}
} // namespace tmux_cxx
