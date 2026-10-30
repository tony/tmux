#include "hook/register_operations.hpp"

#include <tmux_cxx/hook/operations/append_hook.hpp>
#include <tmux_cxx/hook/operations/read_hook_diagnostics.hpp>
#include <tmux_cxx/hook/operations/read_hooks.hpp>
#include <tmux_cxx/hook/operations/remove_hook_member.hpp>
#include <tmux_cxx/hook/operations/set_hook.hpp>
#include <tmux_cxx/hook/operations/set_hook_member.hpp>
#include <tmux_cxx/hook/operations/unset_hook.hpp>

namespace tmux_cxx {
Result<void> register_hook_operations(protocol::native::OperationRegistry &registry) {
    if (auto registered = registry.add<SetHook>(); !registered)
        return registered;
    if (auto registered = registry.add<AppendHook>(); !registered)
        return registered;
    if (auto registered = registry.add<SetHookMember>(); !registered)
        return registered;
    if (auto registered = registry.add<RemoveHookMember>(); !registered)
        return registered;
    if (auto registered = registry.add<UnsetHook>(); !registered)
        return registered;
    if (auto registered = registry.add<ReadHooks>(); !registered)
        return registered;
    return registry.add<ReadHookDiagnostics>();
}
} // namespace tmux_cxx
