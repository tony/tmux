#pragma once

#include <tmux_cxx/tmux_error.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace tmux_cxx {
/** @brief Copy terminal capabilities independently of ncurses storage and global selection. */
struct ClientTerminfo {
    std::vector<std::string> capabilities; ///< Raw terminfo name=value entries for identification.
    std::string restoration; ///< Unparameterized exit capabilities for unexpected server loss.
};

/** @brief Read bounded standard capabilities before the standalone client creates worker threads.
 * @note Borrows the output descriptor and preserves the previous ncurses terminal selection.
 */
Result<ClientTerminfo> read_client_terminfo(std::string_view terminal_type, int output_descriptor);
} // namespace tmux_cxx
