#pragma once

#include <tmux_cxx/tmux_error.hpp>

#include <string>
#include <string_view>

namespace tmux_cxx {
/** @brief Accept nonempty UTF-8 window names up to 128 bytes without ASCII controls or DEL. */
bool valid_window_name(std::string_view name);
/** @brief Derive the bounded initial name from one literal shell-command argument. */
Result<std::string> default_window_name(std::string_view command);
} // namespace tmux_cxx
