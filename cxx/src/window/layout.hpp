#pragma once

#include <tmux_cxx/identity.hpp>
#include <tmux_cxx/pane/resize_direction.hpp>
#include <tmux_cxx/pane/split_orientation.hpp>
#include <tmux_cxx/terminal/terminal_snapshot.hpp>
#include <tmux_cxx/tmux_error.hpp>
#include <tmux_cxx/window/layout_preset.hpp>

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tmux_cxx {
/** @brief Preset constraints shared by layout commands. */
inline constexpr std::string_view window_layout_support =
    "named layouts use default main sizes; custom layouts are unsupported";

/** @brief Describe one layout leaf without exposing the owning tree. */
struct PaneGeometry {
    PaneId pane;             ///< Pane occupying this leaf.
    std::uint32_t top;       ///< Derived top row within the window.
    std::uint32_t left;      ///< Derived left column within the window.
    terminal::CellSize size; ///< Interior dimensions excluding layout borders.
};

/** @brief Own a window's ordered pane-partition tree and derived leaf geometry. */
class WindowLayout {
  public:
    /** @brief Internal tree cell shared only by layout implementation algorithms. */
    struct Cell;
    /** @brief Create a single-leaf layout covering the complete window. */
    WindowLayout(PaneId pane, terminal::CellSize size);
    /** @brief Deep-copy layout ownership without sharing mutable cells. */
    WindowLayout(const WindowLayout &other);
    /** @brief Replace this layout with an independent deep copy. */
    WindowLayout &operator=(const WindowLayout &other);
    /** @brief Transfer complete tree ownership. */
    WindowLayout(WindowLayout &&) noexcept;
    /** @brief Replace this layout by transferring complete tree ownership. */
    WindowLayout &operator=(WindowLayout &&) noexcept;
    /** @brief Release the complete layout tree. */
    ~WindowLayout();
    /** @brief Divide one leaf equally after reserving a one-cell border. */
    Result<void> split(PaneId target, PaneId new_pane, PaneSplitOrientation orientation);
    /** @brief Remove a non-final leaf and reclaim its space into the preceding sibling, or next
     * for the first.
     *
     * Invalid identities and the final leaf leave this layout unchanged. */
    Result<void> remove(PaneId pane);
    /** @brief Refit the tree to bounded window dimensions while preserving every leaf minimum. */
    Result<terminal::CellSize> resize(terminal::CellSize requested);
    /** @brief Move the nearest matching pane border, clamp at subtree minima, and report changed
     * geometry. */
    Result<bool> resize_pane(PaneId pane, PaneResizeDirection direction, std::uint32_t cells);
    /** @brief Report an ancestor border on the requested axis, even when its panes cannot shrink
     * further. */
    bool has_pane_border(PaneId pane, PaneResizeDirection direction) const;
    /** @brief Apply positive absolute columns then rows, clamp at subtree minima, and report
     * changed geometry. */
    Result<bool> resize_pane_to(PaneId pane, std::optional<std::uint32_t> columns,
                                std::optional<std::uint32_t> rows);
    /** @brief Rebuild a named layout from logical pane order and report structural changes.
     *
     * Invalid presets, membership, or terminal capacity leave this tree unchanged. */
    Result<bool> arrange(WindowLayoutPreset preset, std::span<const PaneId> pane_order);
    /** @brief Copy leaf geometry in geometric traversal order. */
    std::vector<PaneGeometry> panes() const;
    /** @brief Copy one pane's geometry when that pane belongs to this layout. */
    std::optional<PaneGeometry> pane(PaneId pane) const;
    /** @brief Return the root dimensions currently owned by this layout. */
    terminal::CellSize size() const;
    /** @brief Serialize the complete tree in tmux layout syntax with its sixteen-bit checksum. */
    std::string dump() const;

  private:
    std::unique_ptr<Cell> root_; ///< Exclusive root of the window's partition tree.
};
} // namespace tmux_cxx
