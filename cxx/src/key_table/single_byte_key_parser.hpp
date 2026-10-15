#pragma once

#include <tmux_cxx/key_table/key_code.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <optional>
#include <string_view>

namespace tmux_cxx::key_table {
/** @brief Value grammar shared by session prefix options. */
inline constexpr std::string_view single_byte_key_support =
    "prefix and prefix2 accept None, one ASCII byte, or C-a through C-z; broader tmux key syntax "
    "is unsupported";

/** @brief Parse None, one ASCII byte, or a control letter into an optional key. */
Result<std::optional<KeyCode>> parse_single_byte_key(std::string_view text);
} // namespace tmux_cxx::key_table
