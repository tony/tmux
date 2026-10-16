#pragma once

#include <string>
#include <string_view>

namespace tmux_cxx::commands {
/** @brief Escape NUL-free display text using tmux 3.7 byte and UTF-8 rules.
 * @details Double-quoted text protects quotes and variable prefixes from later interpretation. */
std::string escape_display_text(std::string_view source, bool double_quoted);
/** @brief Serialize one NUL-free command argument with tmux 3.7 display quoting. */
std::string escape_argument(std::string_view argument);
} // namespace tmux_cxx::commands
