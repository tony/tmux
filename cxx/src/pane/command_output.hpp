#pragma once

#include "pane/copy_mode_backing.hpp"
#include "terminal/terminal_state.hpp"

#include <string_view>

namespace tmux_cxx {
/** @brief Describe retained-row displacement and final backing transitions after one command
 * append. */
struct CommandOutputChange {
    std::uint64_t discarded_rows; ///< Exact primary-history prefix loss during this append.
    bool reset_backing; ///< History cleared or the final active buffer differs from entry.
};

/** @brief Own bounded parsed command rows independently of pane program output and input. */
class PaneCommandOutput {
  public:
    /** @brief Create command backing at fixed entry geometry using the existing terminal bounds.
     */
    explicit PaneCommandOutput(terminal::CellSize size);
    /** @brief Append bounded LF-delimited command lines, preserving parser state and discarding
     * generated replies locally.
     * @details Empty text preserves backing. Final buffer transitions and history clears reset
     * navigation; intermediate alternate-buffer changes ending on the original buffer do not.
     */
    Result<CommandOutputChange> append(std::string_view text);
    /** @brief Copy chronological command rows with source-qualified evidence and top-entry
     * coordinates. */
    CopyModeBacking capture() const;

  private:
    terminal::TerminalState terminal_; ///< Separate parser retained at its original geometry.
    bool has_line_ = false;            ///< A prior logical line requires CRLF before the next one.
};
} // namespace tmux_cxx
