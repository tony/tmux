#pragma once

#include "commands/command.hpp"
#include "commands/tmux_format_context.hpp"

#include <tmux_cxx/client/operations/list_clients.hpp>
#include <tmux_cxx/pane/operations/list_panes.hpp>
#include <tmux_cxx/pane/operations/read_pane_status.hpp>
#include <tmux_cxx/session/operations/list_sessions.hpp>
#include <tmux_cxx/session/operations/read_session_window_selection.hpp>
#include <tmux_cxx/window/operations/read_window.hpp>
#include <tmux_cxx/window/operations/read_window_layout.hpp>
#include <tmux_cxx/window/operations/read_window_zoom.hpp>
#include <tmux_cxx/window_link/operations/list_window_links.hpp>

#include <array>
#include <string_view>
#include <vector>

namespace tmux_cxx::commands {
/** @brief Default and ambiguity rules shared by format target resolution. */
inline constexpr std::string_view format_target_support =
    "read targets use live queued defaults, then attachment, then the most recently active "
    "session; "
    "ambiguous linked %pane/@window targets require session:index[.pane_index]; prefixes, "
    "patterns, "
    "and relative targets are unsupported";
/** @brief Failure and indexing conventions shared by list targets. */
inline constexpr std::string_view format_list_target_support =
    "missing list targets fail; membership and pane base indices start at zero and are not "
    "configurable";

/** @brief Declare every typed query used by format target capture and row materialization. */
inline constexpr std::array format_target_operations{
    ListSessions::description.id,    ListClients::description.id,
    ListWindowLinks::description.id, ReadSessionWindowSelection::description.id,
    ReadWindow::description.id,      ReadWindowLayout::description.id,
    ReadWindowZoom::description.id,  ListPanes::description.id,
    ReadPaneStatus::description.id};
/** @brief Retain one session's indexed memberships and selection for coherent command context. */
struct FormatSessionTarget {
    SessionFormatValues values; ///< Session identity, membership count, and attached-client count.
    std::vector<WindowLinkSnapshot> links; ///< Memberships ordered by session-local index.
    WindowLinkId current;                  ///< Session's selected membership.
    std::optional<WindowLinkId> previous;  ///< Most recently selected surviving alternative.
};
/** @brief Capture session topology once without assigning shared windows an exclusive parent. */
struct FormatTargets {
    Server &server; ///< Server observed through declared typed operations.
    std::vector<FormatSessionTarget> sessions; ///< Session contexts ordered by name.
    std::optional<SessionId> attached; ///< Session attached to the invoking client, when present.
    std::optional<CommandTarget> current = std::nullopt;
    ///< Validated command default or captured recent-session fallback.
    std::shared_ptr<const HookInvocation> hook; ///< Trigger facts shared by every row and filter.
};
/** @brief Retain one membership's format context and complete logical pane order. */
struct FormatWindowTarget {
    TmuxFormatContext context; ///< Owned membership, shared window, and active-pane observations.
    std::vector<PaneSnapshot> panes; ///< Logical pane order including hidden panes.
    /** @brief Copy the complete session, membership, window, and pane identities captured for this
     * target. */
    CommandTarget command_target() const;
};
/** @brief Capture topology, valid command defaults, attachment, and recent-session fallback. */
Result<FormatTargets> capture_format_targets(CommandInvocation &invocation);
/** @brief Resolve explicit sessions or captured defaults before attachment and single-session
 * fallback. */
Result<const FormatSessionTarget *> resolve_format_session(const FormatTargets &targets,
                                                           std::optional<std::string_view> target);
/** @brief Materialize one session membership's shared window and active-pane facts through typed
 * queries. */
Result<FormatWindowTarget> capture_format_window(const FormatTargets &targets,
                                                 const FormatSessionTarget &session,
                                                 const WindowLinkSnapshot &link);
/** @brief Replace only pane context with a live status query and its preserved logical ordinal. */
Result<void> select_format_pane(const FormatTargets &targets, FormatWindowTarget &window,
                                PaneId pane);
/** @brief Resolve explicit targets or validated command defaults while preserving exact session
 * membership and pane identities. */
Result<FormatWindowTarget> resolve_format_target(const FormatTargets &targets,
                                                 std::optional<std::string_view> target);
} // namespace tmux_cxx::commands
