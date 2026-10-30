#pragma once

#include "client/prompt_history.hpp"
#include "configuration/source_file_reader.hpp"
#include "configuration/startup_configuration.hpp"
#include "hook/hook_diagnostics.hpp"
#include "key_table/server_key_tables.hpp"
#include "pane/pending_copy_resize.hpp"
#include "pane/program.hpp"
#include "paste_buffer/paste_buffer_store.hpp"
#include "server/api_catalogs.hpp"
#include "session/session.hpp"
#include "session/session_event_journal.hpp"
#include "session/session_options.hpp"
#include "wait_channel/wait_channel_store.hpp"
#include "window/window.hpp"
#include "window/window_options.hpp"
#include "window_link/window_link.hpp"
#include <tmux_cxx/server/server.hpp>

#include <map>
#include <memory>
#include <span>
#include <vector>

namespace tmux_cxx {
struct Client;
struct Pane;
/** @brief Own the server's entity graph and allocate identities that are never reused during its
 * lifetime. */
struct Server::State {
    /** @brief Adopt frozen API catalogs before constructing the entities and queues that use them.
     */
    explicit State(ServerApiCatalogs catalogs);
    /** @brief Release server-owned entities and pending work. */
    ~State();
    const ServerApiCatalogs api_catalogs; ///< Validated server-lifetime API definitions.
    ServerKeyTables key_tables;           ///< Mutable tables and client-retained table accounting.
    std::string server_instance;          ///< Random identity scoped to this server lifetime.
    std::uint64_t next_session_identity = 1;     ///< Session identity allocation counter.
    std::uint64_t next_session_name_ordinal = 0; ///< Persistent numeric-name allocation counter.
    std::uint64_t session_activity =
        0; ///< Ordered accepted session activity, separate from revisions.
    std::uint64_t client_activity =
        0; ///< Ordered accepted client activity, separate from revisions.
    std::uint64_t next_window_identity = 1;      ///< Window identity allocation counter.
    std::uint64_t next_window_link_identity = 1; ///< Window-link identity allocation counter.
    std::uint64_t next_pane_identity = 1;        ///< Pane identity allocation counter.
    std::uint64_t next_client_identity = 1;      ///< Client identity allocation counter.
    std::uint64_t revision = 0; ///< Server mutation sequence shared by entity snapshots.
    options::OptionTable global_session_options =
        session_options::global_defaults(); ///< Defaults and global values inherited by sessions.
    options::OptionTable global_window_options =
        window_options::global_defaults(); ///< Defaults and global values inherited by shared
                                           ///< windows.
    HookTable global_session_hooks;        ///< Global assignments inherited by session hooks.
    HookTable global_window_hooks; ///< Global assignments inherited by window and pane hooks.
    std::map<SessionId, Session>
        sessions;                       ///< Persistent session entities indexed by stable identity.
    std::map<WindowId, Window> windows; ///< Shared windows independent of session membership.
    std::map<WindowLinkId, WindowLink>
        window_links; ///< Session memberships retaining shared windows.
    std::map<PaneId, std::unique_ptr<Pane>>
        panes; ///< Owned PTYs and retained pane output indexed by identity.
    std::map<PaneId, PaneProgram>
        pane_programs; ///< Owned direct children retained through termination and reaping.
    std::map<ClientId, std::unique_ptr<Client>>
        clients; ///< Connection-lifetime clients independent of persistent session ownership.
    PromptHistory prompt_history; ///< Shared accepted commands; each client owns its recall cursor.
    PasteBufferStore
        paste_buffer_store; ///< Bounded automatic and named buffers in newest-first storage order.
    SessionEventJournal
        session_event_journal; ///< Bounded committed facts for owner-qualified observers.
    WaitChannelStore
        wait_channel_store; ///< Server-global signals, locks, and owned wait registrations.
    configuration::SourceFileReader
        source_file_reader;               ///< Bounded acquisition and owned helper cleanup.
    commands::CommandQueue command_queue; ///< Clientless startup and server-owned command work.
    HookDiagnostics hook_diagnostics;     ///< Bounded failures after committed entity changes.
    configuration::StartupConfiguration
        startup_configuration; ///< Selected file, initial-client barrier, and retained causes.
    bool shutdown_attempted =
        false; ///< Prevent another admission or repeated blocking shutdown attempt.
    /** @brief Materialize the session's selected link, shared window, and active pane. */
    SessionSnapshot session_snapshot(const Session &session) const;
    /** @brief Materialize a session membership without exposing server entity pointers. */
    WindowLinkSnapshot window_link_snapshot(const WindowLink &link) const;
    /** @brief Materialize attachment and terminal dimensions without exposing a live client. */
    ClientSnapshot client_snapshot(const Client &client) const;
    /** @brief Materialize one layout leaf with its owning window revision and selection state. */
    PaneSnapshot pane_snapshot(const Window &window, const PaneGeometry &geometry) const;
    /** @brief Prepare copy reflow before terminal sizing; return candidates without changing live
     * modes. */
    Result<std::vector<PendingPaneCopyResize>>
    resize_pane_terminals(std::span<const PaneGeometry> geometries,
                          std::span<const PaneGeometry> previous);
    /** @brief Commit prepared mode values after the containing geometry mutation succeeds. */
    void commit_pane_copy_resizes(std::span<PendingPaneCopyResize> candidates) noexcept;
    /** @brief Attempt every prior pane size; already delivered program signals remain observable.
     */
    Result<void> restore_pane_terminal_sizes(std::span<const PaneGeometry> geometries);
};
} // namespace tmux_cxx
