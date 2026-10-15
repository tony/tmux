#pragma once

#include <tmux_cxx/pane/copy_mode_source.hpp>
#include <tmux_cxx/pane/copy_position.hpp>
#include <tmux_cxx/terminal/terminal_history_snapshot.hpp>

namespace tmux_cxx {
/** @brief Own chronological copy rows with source-qualified evidence and absolute entry positions.
 */
struct CopyModeBacking {
    terminal::CellSize size; ///< Display dimensions used to interpret retained row widths.
    CopyPosition cursor;     ///< Absolute backing cursor, independent of a program terminal cursor.
    std::uint32_t viewport_top;                ///< First backing row shown on entry.
    std::vector<terminal::TerminalLine> lines; ///< Owned rows with soft-wrap and occupied extent.
    CopyModeSource source; ///< Actual program capture or command parser evidence.
};
} // namespace tmux_cxx
