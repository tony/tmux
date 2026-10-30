#pragma once

#include <tmux_cxx/tmux_error.hpp>

namespace tmux_cxx::commands {
class CommandRegistry;
}
namespace tmux_cxx {
/** @brief Register stock runtime key assignment, removal, and copied inspection. */
Result<void> register_key_table_commands(commands::CommandRegistry &registry);
} // namespace tmux_cxx
