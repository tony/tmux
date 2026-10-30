#pragma once

#include <tmux_cxx/client/client_snapshot.hpp>
#include <tmux_cxx/hook/hook_diagnostics_snapshot.hpp>
#include <tmux_cxx/hook/hook_table_snapshot.hpp>
#include <tmux_cxx/key_table/key_tables_snapshot.hpp>
#include <tmux_cxx/pane/copy_cursor_destination.hpp>
#include <tmux_cxx/pane/copy_cursor_direction.hpp>
#include <tmux_cxx/pane/copy_mode_snapshot.hpp>
#include <tmux_cxx/pane/copy_scroll_motion.hpp>
#include <tmux_cxx/pane/copy_selection_disposition.hpp>
#include <tmux_cxx/pane/pane_snapshot.hpp>
#include <tmux_cxx/pane/pane_status_snapshot.hpp>
#include <tmux_cxx/pane/pane_text_snapshot.hpp>
#include <tmux_cxx/pane/resize_direction.hpp>
#include <tmux_cxx/pane/split_orientation.hpp>
#include <tmux_cxx/paste_buffer/paste_buffer_snapshot.hpp>
#include <tmux_cxx/protocol/tmux/stock_connection_compatibility.hpp>
#include <tmux_cxx/server/startup_configuration_snapshot.hpp>
#include <tmux_cxx/session/session_prefix_keys.hpp>
#include <tmux_cxx/session/session_snapshot.hpp>
#include <tmux_cxx/session/session_window_selection_snapshot.hpp>
#include <tmux_cxx/terminal/terminal_snapshot.hpp>
#include <tmux_cxx/tmux_error.hpp>
#include <tmux_cxx/wait_channel/wait_channel_wait.hpp>
#include <tmux_cxx/window/layout_preset.hpp>
#include <tmux_cxx/window/operations/set_window_option.hpp>
#include <tmux_cxx/window/window_layout_snapshot.hpp>
#include <tmux_cxx/window/window_options_snapshot.hpp>
#include <tmux_cxx/window/window_snapshot.hpp>
#include <tmux_cxx/window/window_zoom_snapshot.hpp>
#include <tmux_cxx/window_link/window_link_snapshot.hpp>

#include <chrono>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace tmux_cxx {
class StockClientLifecycle;
class ClientCommandQueue;
class ServerSourceFiles;
class ClientTerminalRouting;
class ClientViewRefresh;
class LatestClientWindowSize;
class PaneOutputReader;
class SessionEventReader;
class SessionSelection;
class SessionActivity;
class ServerHookTables;
class ServerKeyTables;
/** @brief Own persistent sessions and PTYs; mutation belongs to the server thread.
 * Callers must leave child reaping and owned process-group signaling to this server.
 * @ingroup server */
class Server {
  public:
    /** @brief Validate frozen API catalogs and establish an unpredictable server identity. */
    Server();
    /** @brief Stop owned programs with a bounded shutdown; never destroy sessions through
     * connection disposal. */
    ~Server();
    /** @brief Prevent copying the owner of persistent tmux state. */
    Server(const Server &) = delete;
    /** @brief Prevent replacing persistent state through copy assignment. */
    Server &operator=(const Server &) = delete;
    /** @brief Borrow the server identity until server destruction. */
    const std::string &server_instance() const;
    /** @brief Copy startup progress and retained causes without consuming them. */
    StartupConfigurationSnapshot startup_configuration() const;
    /** @brief Replace one key's complete body after validating its spelling, commands, and limits.
     * @details Bodies use control-command grammar. Rejected updates preserve the previous binding;
     * admitted commands retain their original definitions through replacement or removal. */
    Result<void> bind_key(std::string_view table, std::string_view key,
                          std::string_view command_text,
                          std::optional<std::string_view> note = std::nullopt);
    /** @brief Remove one key without restoring defaults; report whether it existed. */
    Result<bool> unbind_key(std::string_view table, std::string_view key);
    /** @brief Remove a named table and reset clients selecting that object to an empty or existing
     * root. */
    Result<bool> remove_key_table(std::string_view table);
    /** @brief Copy current named tables and their retained command definitions. */
    Result<KeyTablesSnapshot> key_tables() const;
    /** @brief Select an existing table for one attached client; reject stale identities without
     * fallback. */
    Result<void> select_client_key_table(ClientId client, std::string_view table);
    /** @brief Replace a supported hook after validating its owner and complete command body.
     * @details Absent text creates an empty override; present empty text occupies index zero.
     * Bodies use control-command grammar; rejected updates preserve the previous assignment.
     */
    Result<void> set_hook(HookOwner owner, std::string_view name,
                          std::optional<std::string_view> command_text);
    /** @brief Append a validated body at the first free local index without inheriting parent
     * members. */
    Result<std::uint32_t> append_hook(HookOwner owner, std::string_view name,
                                      std::string_view command_text);
    /** @brief Replace one local index after complete validation; empty text retains an occupied
     * index. */
    Result<void> set_hook_member(HookOwner owner, std::string_view name, std::uint32_t index,
                                 std::string_view command_text);
    /** @brief Remove one local index while preserving an empty override; return whether it existed.
     */
    Result<bool> remove_hook_member(HookOwner owner, std::string_view name, std::uint32_t index);
    /** @brief Restore inheritance by removing a local override; return whether it existed. */
    Result<bool> unset_hook(HookOwner owner, std::string_view name);
    /** @brief Copy supported hooks and local definitions after validating the owner's lifetime.
     * @details Absence, empty overrides, and empty indexed bodies remain distinct; inherited bodies
     * are not materialized.
     */
    Result<HookTableSnapshot> hooks(HookOwner owner) const;
    /** @brief Copy retained hook failures and cumulative losses without waiting or consuming them.
     * @details Retains at most 64 records and 128 KiB of trigger/error text. Reading does not run
     * pending hooks or establish their completion; successful mutations remain committed. */
    HookDiagnosticsSnapshot hook_diagnostics() const;
    /** @brief Consume a remembered signal or own one bounded or indefinite wait registration. */
    Result<WaitChannelWait> wait_for_signal(std::string_view channel,
                                            std::optional<std::uint32_t> timeout_ms = 750);
    /** @brief Signal all current channel waiters using tmux's remembered-signal rules. */
    Result<void> signal_wait_channel(std::string_view channel);
    /** @brief Acquire a global channel lock or own one FIFO lock-wait registration. */
    Result<WaitChannelWait> lock_wait_channel(std::string_view channel,
                                              std::optional<std::uint32_t> timeout_ms = 750);
    /** @brief Transfer or release a global channel lock independently of wait-object disposal. */
    Result<void> unlock_wait_channel(std::string_view channel);
    /** @brief Create a persistent session, its first window, and a PTY-backed pane.
     *
     * Names require UTF-8, at most 128 bytes, and no NUL, colon, period, or line-break characters.
     */
    Result<SessionSnapshot> create_session(std::optional<std::string> name, std::string command,
                                           terminal::CellSize initial_size = {24, 80});
    /** @brief Materialize sessions in identity order. */
    std::vector<SessionSnapshot> sessions() const;
    /** @brief Rename a live session after validating uniqueness and the replacement name.
     *
     * @see tmux_cxx::Server::create_session for shared name constraints. */
    Result<void> rename_session(SessionId session, std::string name);
    /** @brief Set one implemented server-global session option from canonical tmux text. */
    Result<void> set_global_session_option(std::string_view name, std::string_view value);
    /** @brief Set one live session's local option override from canonical tmux text. */
    Result<void> set_session_option(SessionId session, std::string_view name,
                                    std::string_view value);
    /** @brief Resolve one live session's primary and secondary prefix keys. */
    Result<SessionPrefixKeys> session_prefix_keys(SessionId session) const;
    /** @brief Remove a session's memberships; preserve windows linked into other sessions. */
    Result<void> kill_session(SessionId session);
    /** @brief Materialize connection-lifetime tmux clients without exposing terminal descriptors.
     */
    std::vector<ClientSnapshot> clients() const;
    /** @brief Copy one stock client's selected wire profile, evidence, support, and limits. */
    Result<protocol::tmux::StockConnectionCompatibility>
    stock_client_compatibility(ClientId client) const;
    /** @brief Attach an identified terminal or control client to a retained session. */
    Result<ClientSnapshot> attach_client(ClientId client, SessionId session);
    /** @brief Restore an attached client's terminal and retain both client and session entities. */
    Result<ClientSnapshot> detach_client(ClientId client);
    /** @brief Remeasure an attached client's TTY and apply the latest-client window-size policy. */
    Result<ClientSnapshot> resize_client(ClientId client);
    /** @brief Link a shared window at an unused session index without changing the current
     * selection. */
    Result<WindowLinkSnapshot> link_window(WindowId window, SessionId session, std::uint32_t index);
    /** @brief Remove one window membership; removing the final membership also removes its window
     * and panes. */
    Result<void> unlink_window(WindowLinkId window_link);
    /** @brief Materialize session window memberships in index order. */
    Result<std::vector<WindowLinkSnapshot>> window_links(SessionId session) const;
    /** @brief Copy current and previous session memberships without altering selection history. */
    Result<SessionWindowSelectionSnapshot> session_window_selection(SessionId session) const;
    /** @brief Copy complete and visible tmux layout strings for one shared window. */
    Result<WindowLayoutSnapshot> window_layout(WindowId window) const;
    /** @brief Observe terminal storage and completed exit evidence without draining or reaping a
     * pane. */
    Result<PaneStatusSnapshot> pane_status(PaneId pane) const;
    /** @brief Materialize a shared window's name, selected pane, and mutation revision. */
    Result<WindowSnapshot> window(WindowId window) const;
    /** @copybrief tmux_cxx::ServerConnection::window_zoom */
    Result<WindowZoomSnapshot> window_zoom(WindowId window) const;
    /** @brief Assign a validated window option to global defaults or one shared window's local
     * overrides. */
    Result<void> set_window_option(WindowOptionTarget target, std::string_view name,
                                   std::string_view value);
    /** @brief Copy effective window options from global defaults or one live shared window. */
    Result<WindowOptionsSnapshot> window_options(WindowOptionTarget target) const;
    /** @brief Resolve one live shared window's effective copy-mode key convention. */
    Result<WindowModeKeys> window_mode_keys(WindowId window) const;
    /** @copybrief tmux_cxx::ServerConnection::rename_window
     *
     * An unchanged name preserves the revision. Name constraints match create_window. */
    Result<WindowSnapshot> rename_window(WindowId window, std::string name);
    /** @copybrief tmux_cxx::ServerConnection::select_layout
     *
     * An unzoomed window preserves its revision for an unchanged preset and partition. */
    Result<WindowSnapshot> select_layout(WindowId window, WindowLayoutPreset preset);
    /** @copybrief tmux_cxx::ServerConnection::next_layout */
    Result<WindowSnapshot> next_layout(WindowId window);
    /** @copybrief tmux_cxx::ServerConnection::previous_layout */
    Result<WindowSnapshot> previous_layout(WindowId window);
    /** @brief Create an unselected window, its first membership, and its PTY-backed pane.
     *
     * Names require UTF-8, at most 128 bytes, and no ASCII controls or DEL. */
    Result<WindowLinkSnapshot>
    create_window(SessionId session, std::optional<std::uint32_t> index,
                  std::optional<std::string> name, std::string command = "/bin/sh",
                  std::optional<terminal::CellSize> initial_size = std::nullopt);
    /** @brief Select a live membership in its owning session without changing other sessions'
     * selections. */
    Result<SessionSnapshot> select_window(WindowLinkId window_link,
                                          std::optional<terminal::CellSize> size = std::nullopt);
    /** @copybrief tmux_cxx::ServerConnection::next_window */
    Result<SessionSnapshot> next_window(SessionId session);
    /** @copybrief tmux_cxx::ServerConnection::previous_window */
    Result<SessionSnapshot> previous_window(SessionId session);
    /** @brief Split one pane, start its owned program, and select the materialized new pane. */
    Result<PaneSnapshot> split_pane(PaneId pane, PaneSplitOrientation orientation,
                                    std::string command = "/bin/sh", bool zoom_new_pane = false);
    /** @copybrief tmux_cxx::ServerConnection::resize_pane
     *
     * Zero movement preserves zoom and revision; clamped borders preserve revision when unzoomed.
     */
    Result<PaneSnapshot> resize_pane(PaneId pane, PaneResizeDirection direction,
                                     std::uint32_t cells = 1);
    /** @copybrief tmux_cxx::ServerConnection::resize_pane_to
     *
     * Unchanged geometry and zoom preserve revisions and copy selection; terminal preparation
     * precedes layout commit. */
    Result<PaneSnapshot> resize_pane_to(PaneId pane,
                                        std::optional<std::uint32_t> columns = std::nullopt,
                                        std::optional<std::uint32_t> rows = std::nullopt);
    /** @copybrief tmux_cxx::ServerConnection::select_pane */
    Result<PaneSnapshot> select_pane(PaneId pane, bool preserve_zoom = false);
    /** @copybrief tmux_cxx::ServerConnection::toggle_pane_zoom */
    Result<WindowZoomSnapshot> toggle_pane_zoom(PaneId pane);
    /** @brief Materialize one window's panes in logical pane order. */
    Result<std::vector<PaneSnapshot>> panes(WindowId window) const;
    /** @brief Store up to 256 KiB under an explicit server-global paste-buffer name.
     *
     * Empty data succeeds without changing the buffer store. */
    Result<void> set_paste_buffer(std::string name, std::string bytes);
    /** @copydoc tmux_cxx::ServerConnection::add_paste_buffer */
    Result<std::optional<PasteBufferSnapshot>> add_paste_buffer(std::string bytes);
    /** @copybrief tmux_cxx::ServerConnection::paste_buffers */
    Result<std::vector<PasteBufferSnapshot>> paste_buffers() const;
    /** @brief Copy arbitrary bytes from one explicitly named server-global paste buffer. */
    Result<std::string> read_paste_buffer(std::string_view name) const;
    /** @brief Delete one explicitly named server-global paste buffer. */
    Result<void> delete_paste_buffer(std::string_view name);
    /** @brief Replace line feeds with carriage returns and atomically queue one named buffer for a
     * pane. */
    Result<void> paste_buffer_into_pane(std::string_view name, PaneId pane);
    /** @copybrief tmux_cxx::ServerConnection::paste_top_buffer */
    Result<void> paste_top_buffer(PaneId pane);
    /** @copydoc tmux_cxx::ServerConnection::send_pane_input */
    Result<void> send_pane_input(PaneId pane, std::string_view bytes);
    /** @brief Read retained raw PTY output; report a gap if earlier bytes were discarded. */
    Result<std::string> read_pane_output(PaneId pane) const;
    /** @copybrief tmux_cxx::ServerConnection::read_pane_text */
    Result<PaneTextSnapshot> read_pane_text(PaneId pane) const;
    /** @copybrief tmux_cxx::ServerConnection::enter_copy_mode */
    Result<void> enter_copy_mode(PaneId pane);
    /** @copybrief tmux_cxx::ServerConnection::move_copy_cursor */
    Result<void> move_copy_cursor(PaneId pane, CopyCursorDirection direction,
                                  std::uint32_t count = 1);
    /** @copybrief tmux_cxx::ServerConnection::move_copy_cursor_to */
    Result<void> move_copy_cursor_to(PaneId pane, CopyCursorDestination destination);
    /** @copybrief tmux_cxx::ServerConnection::scroll_copy_mode */
    Result<void> scroll_copy_mode(PaneId pane, CopyScrollMotion motion, std::uint32_t count = 1);
    /** @copybrief tmux_cxx::ServerConnection::begin_copy_selection */
    Result<void> begin_copy_selection(PaneId pane);
    /** @copybrief tmux_cxx::ServerConnection::clear_copy_selection */
    Result<void> clear_copy_selection(PaneId pane);
    /** @copybrief tmux_cxx::ServerConnection::copy_selection */
    Result<std::optional<PasteBufferSnapshot>> copy_selection(
        PaneId pane,
        CopySelectionDisposition disposition = CopySelectionDisposition::clear_selection);
    /** @copybrief tmux_cxx::ServerConnection::cancel_copy_mode */
    Result<void> cancel_copy_mode(PaneId pane);
    /** @copybrief tmux_cxx::ServerConnection::copy_mode */
    Result<CopyModeSnapshot> copy_mode(PaneId pane) const;
    /** @brief Borrow readable PTY descriptors until the next pane mutation or I/O event. */
    std::vector<std::pair<PaneId, int>> pane_pty_descriptors() const;
    /** @brief Advance one pane's input and output within separate 64-KiB byte budgets. */
    void advance_pane_pty_io(PaneId pane);
    /** @brief Report queued program input requiring writable PTY readiness. */
    bool pane_pty_write_pending(PaneId pane) const;
    /** @brief Pause output parsing while earlier terminal replies await input capacity. */
    bool pane_pty_read_blocked(PaneId pane) const;
    /** @brief Reap exited pane children without waiting for running processes. */
    void reap_pane_programs();
    /** @brief Borrow owned child-exit descriptors, including programs whose panes were already
     * removed. */
    std::vector<int> pane_program_readiness_descriptors() const;
    /** @brief Return the earliest owned program-termination deadline for readiness scheduling. */
    std::optional<std::chrono::steady_clock::time_point> next_pane_program_deadline() const;
    /** @brief Close server resources and reap owned programs within 700 milliseconds; report any
     * remaining child explicitly. */
    Result<void> shutdown();

  private:
    friend struct ServerApiCatalogs;
    friend class StockClientLifecycle;
    friend class ClientCommandQueue;
    friend class ClientCommandOutput;
    friend class ClientActivity;
    friend class AttachedClientSelection;
    friend struct OpenClientPrompt;
    friend struct RequestClientDetach;
    friend class ClientKeyInput;
    friend class ServerSourceFiles;
    friend class ServerCommandQueue;
    friend class ServerStartupConfiguration;
    friend class ClientTerminalRouting;
    friend class ClientViewRefresh;
    friend class LatestClientWindowSize;
    friend class PaneOutputReader;
    friend class PanePaste;
    friend class PaneExit;
    friend class SessionEventReader;
    friend class SessionSelection;
    friend class SessionActivity;
    friend class ServerHookTables;
    friend class ServerKeyTables;
    friend class ServerHookEvents;
    friend class HookDiagnostics;
    struct State;
    /** @brief Spawn one preallocated pane at its owner-qualified initial terminal geometry. */
    Result<void> spawn_pane(PaneId pane, WindowId window, terminal::CellSize size,
                            std::string_view command);
    /** @brief Release one membership and destroy its window after the final membership disappears.
     */
    void remove_window_link(WindowLinkId window_link);
    /** @brief Report mode teardown and close the pane while retaining its child for nonblocking
     * reaping. */
    void retire_pane(PaneId pane);
    std::unique_ptr<State>
        state_; ///< Exclusive owner of sessions, shared windows, memberships, and pane resources.
};

/** @brief Run the daemon; R commits listeners and any inherited first client before configuration.
 *
 * The daemon takes ownership of both supplied descriptors.
 */
int run_server(const std::string &stock_socket_path, int readiness_descriptor = -1,
               std::optional<std::string> startup_configuration_file = std::nullopt,
               int initial_stock_descriptor = -1);
} // namespace tmux_cxx
