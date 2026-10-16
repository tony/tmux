#pragma once

#include <tmux_cxx/pane/pane_snapshot.hpp>
#include <tmux_cxx/pane/pane_status_snapshot.hpp>
#include <tmux_cxx/session/session_snapshot.hpp>
#include <tmux_cxx/window/window_layout_snapshot.hpp>
#include <tmux_cxx/window/window_snapshot.hpp>
#include <tmux_cxx/window_link/window_link_snapshot.hpp>

#include <memory>
#include <optional>

namespace tmux_cxx {
struct HookInvocation;
}
namespace tmux_cxx::commands {
/** @brief Own session values and enumeration facts captured during one command invocation. */
struct SessionFormatValues {
    SessionSnapshot session; ///< Named session observed by this row.
    std::uint64_t windows;   ///< Membership count, including shared windows.
    std::uint64_t attached;  ///< Currently attached clients belonging to this session.
};
/** @brief Retain membership-specific selection separately from shared window values. */
struct WindowLinkFormatValues {
    WindowLinkSnapshot link;              ///< Membership providing this row's session-local index.
    WindowLinkId current;                 ///< Session-owned selected membership.
    std::optional<WindowLinkId> previous; ///< Most recently selected surviving alternative.
    bool zoomed;                          ///< Shared window zoom observed with this membership.
};
/** @brief Own shared window observations without assigning an exclusive parent session. */
struct WindowFormatValues {
    WindowSnapshot window;       ///< Shared name, dimensions, and active pane.
    WindowLayoutSnapshot layout; ///< Complete and currently displayed partitions.
    std::uint64_t panes;         ///< Logical pane count, including hidden panes.
    std::uint64_t links;         ///< Membership count across the server's sessions.
    bool zoomed;                 ///< Shared fullscreen-pane state.
};
/** @brief Own pane observations and its logical index within the shared window. */
struct PaneFormatValues {
    PaneSnapshot pane;         ///< Observed program geometry and shared selection.
    PaneStatusSnapshot status; ///< Independent terminal storage and completed-exit evidence.
    std::uint64_t index; ///< Zero-based logical pane ordinal, independent of layout placement.
    std::uint32_t window_rows;    ///< Shared outer height used for border relationships.
    std::uint32_t window_columns; ///< Shared outer width used for border relationships.
};
/** @brief Own a command row's optional entity observations; missing scopes expand to empty values.
 */
struct TmuxFormatContext {
    std::optional<SessionFormatValues>
        session; ///< Session context, absent after failed optional targeting.
    std::optional<WindowLinkFormatValues> window_link; ///< Selected session membership context.
    std::optional<WindowFormatValues> window;          ///< Shared window context.
    std::optional<PaneFormatValues> pane;              ///< Selected or enumerated pane context.
    std::optional<std::uint64_t> line; ///< Zero-based enumeration ordinal, absent outside listings.
    std::shared_ptr<const HookInvocation>
        hook; ///< Captured trigger facts independent of live row targets.
};
} // namespace tmux_cxx::commands
