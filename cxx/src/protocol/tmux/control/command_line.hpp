#pragma once

#include <tmux_cxx/tmux_error.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace tmux_cxx::protocol::tmux::control {
/** @brief Forward legacy control callers to the shared command-text group parser. */
Result<std::vector<std::vector<std::string>>> parse_command_list(std::string_view line);
/** @brief Forward legacy control callers requiring exactly one parsed command. */
Result<std::vector<std::string>> parse_command_line(std::string_view line);
} // namespace tmux_cxx::protocol::tmux::control
