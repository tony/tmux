#include "register_commands.hpp"

#include "operations/attach_session_command.hpp"
#include "operations/command_prompt_command.hpp"
#include "operations/detach_client_command.hpp"
#include "operations/display_message_command.hpp"
#include "operations/select_client_key_table_command.hpp"

namespace tmux_cxx {
Result<void> register_client_commands(commands::CommandRegistry &registry) {
    if (auto registration = registry.add<DetachClientCommand>(); !registration)
        return registration;
    if (auto registration = registry.add<CommandPromptCommand>(); !registration)
        return registration;
    if (auto registration = registry.add<SelectClientKeyTableCommand>(); !registration)
        return registration;
    if (auto registration = registry.add<DisplayMessageCommand>(); !registration) {
        return registration;
    }
    return registry.add<AttachSessionCommand>();
}
} // namespace tmux_cxx
