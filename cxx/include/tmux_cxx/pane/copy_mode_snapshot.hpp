#pragma once

#include <tmux_cxx/identity.hpp>
#include <tmux_cxx/pane/copy_mode_source.hpp>
#include <tmux_cxx/pane/copy_position.hpp>
#include <tmux_cxx/window/mode_keys.hpp>

#include <optional>
#include <string>
#include <vector>

namespace tmux_cxx {
/** @brief Copy an explicit character selection in frozen backing coordinates.
 * @ingroup panes */
struct CopySelectionSnapshot {
    /** @brief Absolute backing cell where character selection began. */
    CopyPosition anchor;
    /** @brief Current cursor endpoint; extraction inclusion follows the live window key convention.
     */
    CopyPosition end;
};

/** @brief Own the copy viewport, selection, and explicit program or command source evidence.
 * @ingroup panes */
struct CopyModeStateSnapshot {
    /** @brief Current copy viewport height in character cells. */
    std::uint32_t rows;
    /** @brief Current copy viewport width in character cells. */
    std::uint32_t columns;
    /** @brief Retained backing row count after any copy-owned reflow. */
    std::uint32_t backing_lines;
    /** @brief Absolute backing row displayed at the viewport's top. */
    std::uint32_t viewport_top;
    /** @brief Absolute frozen-backing cursor, including a permitted end-of-line position. */
    CopyPosition cursor;
    /** @brief Explicit character selection, absent until selection begins. */
    std::optional<CopySelectionSnapshot> selection;
    /** @brief Retained source evidence, qualified independently of copy navigation and geometry. */
    CopyModeSource source;
    /** @brief Live inherited window convention for input, movement, and extraction. */
    WindowModeKeys mode_keys;
    /** @brief Selection-highlight convention captured when this mode was entered. */
    WindowModeKeys highlight_keys;
    /** @brief Owned UTF-8 visible rows; wide-cell continuations add no duplicate text. */
    std::vector<std::string> lines;
};

/** @brief Observe one pane's copy mode without borrowing server or backing storage.
 * @ingroup panes */
struct CopyModeSnapshot {
    /** @brief Server instance owning this pane and copy observation. */
    std::string server_instance;
    /** @brief Pane identity within the observed server instance. */
    PaneId pane;
    /** @brief Freshness of the pane's chosen display, independent of program-parser revisions. */
    std::uint64_t display_revision;
    /** @brief Copy or command-output mode, absent while the pane displays its program screen. */
    std::optional<CopyModeStateSnapshot> mode;
};
} // namespace tmux_cxx
