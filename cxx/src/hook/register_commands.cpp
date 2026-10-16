#include "hook/register_commands.hpp"

#include "commands/command_registry.hpp"
#include "hook/operations/set_hook_command.hpp"
#include "hook/operations/show_hooks_command.hpp"

namespace tmux_cxx {
Result<void> register_hook_commands(commands::CommandRegistry &registry) {
    if (auto result = registry.add<SetHookCommand>(); !result)
        return result;
    return registry.add<ShowHooksCommand>();
}
} // namespace tmux_cxx
