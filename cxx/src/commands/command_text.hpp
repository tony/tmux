#pragma once

#include <tmux_cxx/tmux_error.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace tmux_cxx::commands {
/** @brief Literal grammar shared by control lines and configuration files. */
inline constexpr std::string_view command_text_support =
    "command text supports registered groups, quotes, escapes, and token-leading comments; "
    "configuration expansion is unsupported";

inline constexpr std::size_t command_file_name_byte_limit = 4096;
///< Maximum shared filename bytes retained separately from command argument accounting.
inline constexpr std::size_t command_file_byte_limit = 1024U * 1024U;
///< Maximum configuration source bytes acquired before whole-file parsing.
inline constexpr std::size_t command_file_command_limit = 256;
///< Maximum prepared commands retained by one configuration file.
inline constexpr std::size_t command_file_argument_byte_limit = 256U * 1024U;
///< Maximum decoded argument bytes including terminators in one configuration file.
/** @brief Own one lexed command and its physical diagnostic line before typed preparation. */
struct ParsedTextCommand {
    std::vector<std::string> arguments; ///< Decoded literal arguments including command spelling.
    std::uint32_t line;                 ///< Physical line where the command's production ends.
};
/** @brief Parse bounded literal configuration, rejecting unsupported expansion and structured
 * syntax.
 * @details Continuations join physical lines; ordinary newlines separate failure groups. */
Result<std::vector<ParsedTextCommand>> parse_configuration_commands(std::string_view text,
                                                                    std::string_view filename);
/** @brief Parse bounded tmux text while preserving quoted arguments and separating commands. */
Result<std::vector<std::vector<std::string>>> parse_command_list(std::string_view text);
/** @brief Parse exactly one command using the shared tmux text grammar. */
Result<std::vector<std::string>> parse_command_line(std::string_view text);
} // namespace tmux_cxx::commands
