#pragma once

#include "hook/hook_table.hpp"
#include "option/option_table.hpp"
#include "window/layout.hpp"
#include "window/window_size.hpp"
#include "window/window_zoom.hpp"

#include <tmux_cxx/identity.hpp>

#include <optional>
#include <set>
#include <string>
#include <vector>

namespace tmux_cxx {
/** @brief Own shared pane membership and selection independently of any linked session. */
struct Window {
    WindowId id;                    ///< Stable identity allocated by this server.
    std::string name;               ///< Shared window name.
    WindowLayout layout;            ///< Visible partition owning displayed pane placement.
    PaneId active;                  ///< Active pane shared by every linked session.
    std::vector<PaneId> pane_order; ///< Logical pane order independent of geometric placement.
    std::set<WindowLinkId> links;   ///< Memberships retaining this window and its panes.
    terminal::CellSize size;        ///< Shared program dimensions selected by the size policy.
    WindowSizePolicy size_policy;   ///< Declared policy for competing attached-client dimensions.
    std::uint64_t revision;         ///< Most recent shared-window mutation.
    options::OptionTable options{}; ///< Local window overrides inheriting server-wide defaults.
    std::optional<WindowLayoutPreset> last_layout_preset{};
    ///< Last successful named choice, independent of later manual geometry changes.
    std::optional<WindowZoom> zoom{}; ///< Saved full partition and its visible zoom target.
    HookTable hooks{}; ///< Shared hook arrays inherited by panes and visible through every link.

    /** @brief Borrow the complete partition, including panes hidden by zoom. */
    const WindowLayout &unzoomed_layout() const;
    /** @brief Copy visible or retained hidden geometry for one member pane. */
    std::optional<PaneGeometry> pane_geometry(PaneId pane) const;
    /** @brief Copy every member's current program geometry, including hidden panes. */
    std::vector<PaneGeometry> pane_geometries() const;
};
} // namespace tmux_cxx
