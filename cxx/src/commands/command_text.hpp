#pragma once

#include <tmux_cxx/tmux_error.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace tmux_cxx::commands {
/** @brief Parse bounded tmux text while preserving quoted arguments and separating commands. */
Result<std::vector<std::vector<std::string>>> parse_command_list(std::string_view text);
/** @brief Parse exactly one command using the shared tmux text grammar. */
Result<std::vector<std::string>> parse_command_line(std::string_view text);
} // namespace tmux_cxx::commands
