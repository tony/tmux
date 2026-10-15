#pragma once

#include <tmux_cxx/tmux_error.hpp>

#include <string>
#include <string_view>

namespace tmux_cxx {
/** @brief Name validation shared by window mutations. */
inline constexpr std::string_view window_name_support =
    "window names require nonempty UTF-8, at most 128 bytes, and no ASCII controls or DEL";
/** @brief Initial-name defaults owned by window creation. */
inline constexpr std::string_view window_initial_name_support =
    "omitted window names derive from the initial command; ongoing automatic renaming is "
    "unsupported";

/** @brief Accept nonempty UTF-8 window names up to 128 bytes without ASCII controls or DEL. */
bool valid_window_name(std::string_view name);
/** @brief Derive the bounded initial name from one literal shell-command argument. */
Result<std::string> default_window_name(std::string_view command);
} // namespace tmux_cxx
