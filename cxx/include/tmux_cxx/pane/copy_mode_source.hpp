#pragma once

#include <cstdint>
#include <variant>

namespace tmux_cxx {
/** @brief Retain program parser and primary-history evidence captured when copy mode began.
 * @ingroup panes */
struct ProgramHistorySource {
    /** @brief Captured program-parser revision, independent of view changes. */
    std::uint64_t revision;
    /** @brief Captured primary-history rows before copy-owned reflow. */
    std::uint32_t history_lines;
    /** @brief Alternate capture excludes hidden primary history. */
    bool alternate_screen;
    /** @brief Captured program state had no contained parser failure. */
    bool complete;
    /** @brief A primary-history prefix was discarded before capture. */
    bool history_gap;
    /** @brief Compare captured program evidence without comparing navigation or copied cells. */
    bool operator==(const ProgramHistorySource &) const = default;
};

/** @brief Describe retained printed command backing without claiming program-history evidence.
 * @ingroup panes */
struct CommandOutputSource {
    /** @brief Command backing revision, independent of the pane program parser. */
    std::uint64_t revision;
    /** @brief Command backing had no contained parser failure. */
    bool complete;
    /** @brief Earlier command rows were discarded from this bounded backing. */
    bool prefix_discarded;
    /** @brief Compare command backing evidence without comparing navigation or copied cells. */
    bool operator==(const CommandOutputSource &) const = default;
};

using CopyModeSource = std::variant<ProgramHistorySource, CommandOutputSource>;
///< Closed source evidence; native tags follow this program-then-command alternative order.
} // namespace tmux_cxx
