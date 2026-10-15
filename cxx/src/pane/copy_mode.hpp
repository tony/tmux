#pragma once

#include "pane/copy_mode_backing.hpp"

#include <tmux_cxx/pane/copy_cursor_destination.hpp>
#include <tmux_cxx/pane/copy_cursor_direction.hpp>
#include <tmux_cxx/pane/copy_position.hpp>
#include <tmux_cxx/pane/copy_scroll_motion.hpp>
#include <tmux_cxx/pane/pane_screen_snapshot.hpp>
#include <tmux_cxx/terminal/terminal_history_snapshot.hpp>
#include <tmux_cxx/tmux_error.hpp>
#include <tmux_cxx/window/mode_keys.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace tmux_cxx {
/** @brief Capture and reentry guarantees owned by copy mode. */
inline constexpr std::string_view copy_mode_capture_support =
    "basic copy mode freezes captured cells while program parsing and raw output continue; reentry "
    "preserves the capture; cancel restores the live program display";
/** @brief Selection conventions shared by native and stock copy actions. */
inline constexpr std::string_view copy_mode_selection_support =
    "copy selections use live window mode-keys for endpoint inclusion and cached entry keys for "
    "reverse highlighting; extraction preserves whole UTF-8 cells";
/** @brief Backing-source fidelity exposed by copy-mode reflow. */
inline constexpr std::string_view copy_mode_reflow_support =
    "copy reflow preserves written-space extent and soft wraps; historical erased-cell high-water "
    "marks and original tab provenance are unavailable";

/** @brief Retain copy-mode coordinates, frozen-source evidence, and independent display freshness.
 */
struct CopyModeState {
    terminal::CellSize size;                      ///< Current mode display dimensions.
    CopyPosition cursor;                          ///< Absolute cursor within frozen backing.
    std::uint32_t viewport_top;                   ///< Absolute first visible backing row.
    std::optional<CopyPosition> selection_anchor; ///< Anchor whose endpoint is the current cursor.
    std::uint32_t retained_rows;                  ///< Current backing row count after any reflow.
    CopyModeSource source;  ///< Source-qualified capture evidence, separate from view freshness.
    std::uint64_t revision; ///< Mode display sequence independent of parsing.
    WindowModeKeys highlight_keys; ///< Selection-highlight convention captured on entry.
    /** @brief Compare copied mode metadata without retaining backing-row references. */
    bool operator==(const CopyModeState &) const = default;
};

/** @brief Own frozen terminal rows, character selection, navigation, and independent resize
 * candidates. */
class CopyMode {
  public:
    /** @brief Validate and own chronological backing while caching entry-time highlight keys. */
    static Result<CopyMode> capture(terminal::TerminalHistorySnapshot backing,
                                    WindowModeKeys highlight_keys);
    /** @brief Validate source-qualified rows without inventing program-history evidence. */
    static Result<CopyMode> capture(CopyModeBacking backing, WindowModeKeys highlight_keys);
    /** @brief Reflow raw command rows to the current view, preserving surviving source positions;
     * resets clear navigation and selection. */
    Result<bool> refresh_command_output(CopyModeBacking backing, std::uint64_t discarded_rows,
                                        bool reset_backing, WindowModeKeys keys);
    /** @brief Move a counted relative cursor using the current window's key convention. */
    Result<bool> move(CopyCursorDirection direction, std::uint32_t count, WindowModeKeys keys);
    /** @brief Move directly to an uncounted logical-line or history boundary. */
    Result<bool> move_to(CopyCursorDestination destination, WindowModeKeys keys);
    /** @brief Scroll counted line, half-page, or page steps using current cursor conventions. */
    Result<bool> scroll(CopyScrollMotion motion, std::uint32_t count, WindowModeKeys keys);
    /** @brief Start character selection at the current frozen-backing cursor. */
    bool begin_selection();
    /** @brief Clear selection and clip its cursor using the current window's key convention. */
    Result<bool> clear_selection(WindowModeKeys keys);
    /** @brief Extract bounded UTF-8 selection bytes without changing mode state. */
    Result<std::string> selected_text(WindowModeKeys keys, std::size_t byte_limit) const;
    /** @brief Prepare resized backing and current-key cursor without changing this mode. */
    Result<CopyMode> resized(terminal::CellSize size, WindowModeKeys keys) const;
    /** @brief Copy the visible frozen display and its entry-style selection highlighting. */
    PaneScreenSnapshot screen_snapshot() const;
    /** @brief Borrow mode metadata until the next mode mutation or destruction. */
    const CopyModeState &state() const { return state_; }

  private:
    /** @brief Retain physical command-row boundaries without duplicating captured cells. */
    struct CommandSourceRow {
        std::uint32_t used_columns; ///< Written cell extent at the fixed parser geometry.
        bool continuation;          ///< This physical row continues its predecessor.
    };
    /** @brief Initialize owned backing after capture has validated its dimensions and cells. */
    CopyMode(CopyModeBacking backing, WindowModeKeys highlight_keys);
    /** @brief Measure the visible row extent after source-defined trailing-space trimming. */
    std::uint32_t line_length(std::uint32_t row) const;
    /** @brief Resolve the current key-style cursor limit for one backing row. */
    std::uint32_t cursor_limit(std::uint32_t row, WindowModeKeys keys) const;
    /** @brief Keep the absolute cursor inside the visible mode viewport. */
    void reveal_cursor();
    /** @brief Record a visible state change while preserving the captured source revision. */
    bool record_change(const CopyModeState &previous);
    std::vector<terminal::TerminalLine> rows_; ///< Owned chronological cells at retained widths.
    std::vector<CommandSourceRow>
        command_source_rows_; ///< Previous raw command capture used to rebase source positions.
    terminal::CellSize source_size_; ///< Entry parser geometry, independent of the resized view.
    std::uint32_t content_rows_;     ///< Repacked source rows, excluding synthetic display padding.
    CopyModeState state_;            ///< Cursor, selection, viewport, and source evidence.
    std::uint32_t preferred_column_ = 0; ///< Horizontal goal retained across vertical movement.
    std::uint32_t previous_line_length_ =
        0; ///< Prior row extent used by tmux's end-of-line affinity.
};
} // namespace tmux_cxx
