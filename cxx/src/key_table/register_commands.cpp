#include "key_table/register_commands.hpp"

#include "commands/command_registry.hpp"
#include "key_table/operations/bind_key_command.hpp"
#include "key_table/operations/list_keys_command.hpp"
#include "key_table/operations/unbind_key_command.hpp"

namespace tmux_cxx {
Result<void> register_key_table_commands(commands::CommandRegistry &registry) {
    if (auto result = registry.add<BindKeyCommand>(); !result)
        return result;
    if (auto result = registry.add<UnbindKeyCommand>(); !result)
        return result;
    return registry.add<ListKeysCommand>();
}
} // namespace tmux_cxx
