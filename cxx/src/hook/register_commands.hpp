#pragma once

#include <tmux_cxx/tmux_error.hpp>

namespace tmux_cxx::commands {
class CommandRegistry;
}
namespace tmux_cxx {
/** @brief Register stock hook assignment and inspection with their shared operation prerequisites.
 */
Result<void> register_hook_commands(commands::CommandRegistry &registry);
} // namespace tmux_cxx
