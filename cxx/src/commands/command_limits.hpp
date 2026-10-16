#pragma once

#include <cstddef>

namespace tmux_cxx::commands {
inline constexpr std::size_t command_group_argument_limit = 1000;
///< Maximum arguments admitted by one submitted command group.
inline constexpr std::size_t command_group_byte_limit = 64U * 1024U;
///< Maximum submitted text or retained argument bytes in one group.
} // namespace tmux_cxx::commands
