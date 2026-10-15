#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace tmux_cxx::commands {
/** @brief Retain one command's physical source line while sharing its immutable filename. */
struct CommandLocation {
    std::shared_ptr<const std::string> file; ///< Shared source filename, absent for non-file input.
    std::uint32_t line = 0; ///< Parser-recorded physical line, zero outside configuration files.
};
} // namespace tmux_cxx::commands
