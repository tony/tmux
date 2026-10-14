#include "wait_channel/register_commands.hpp"

#include "commands/command_registry.hpp"
#include "wait_channel/wait_for_command.hpp"

namespace tmux_cxx {
Result<void> register_wait_channel_commands(commands::CommandRegistry &registry) {
    return registry.add<WaitForCommand>();
}
} // namespace tmux_cxx
