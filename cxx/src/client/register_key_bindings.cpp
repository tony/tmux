#include "client/register_key_bindings.hpp"

#include "client/operations/command_prompt_key_binding.hpp"
#include "client/operations/detach_client_key_binding.hpp"

namespace tmux_cxx {
Result<void> register_client_key_bindings(key_table::KeyBindingRegistry &registry) {
    if (auto registration = registry.add<CommandPromptKeyBinding>(); !registration)
        return registration;
    return registry.add<DetachClientKeyBinding>();
}
} // namespace tmux_cxx
