#pragma once

#include <tmux_cxx/tmux_error.hpp>

namespace tmux_cxx::commands {
class CommandRegistry;
}
namespace tmux_cxx {
/** @brief Register tmux wait-for and its alias with all four typed channel-operation dependencies.
 */
Result<void> register_wait_channel_commands(commands::CommandRegistry &registry);
} // namespace tmux_cxx
