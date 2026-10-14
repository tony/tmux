#include "protocol/tmux/control/command_line.hpp"

#include "commands/command_text.hpp"

namespace tmux_cxx::protocol::tmux::control {
Result<std::vector<std::vector<std::string>>> parse_command_list(std::string_view line) {
    return commands::parse_command_list(line);
}
Result<std::vector<std::string>> parse_command_line(std::string_view line) {
    return commands::parse_command_line(line);
}
} // namespace tmux_cxx::protocol::tmux::control
