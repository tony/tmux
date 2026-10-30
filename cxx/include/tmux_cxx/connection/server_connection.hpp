#pragma once

#include <tmux_cxx/client/client_snapshot.hpp>
#include <tmux_cxx/connection/native_request_scope.hpp>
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
#include <tmux_cxx/protocol/native/operation.hpp>
#include <tmux_cxx/protocol/tmux/stock_connection_compatibility.hpp>
#include <tmux_cxx/server/startup_configuration_snapshot.hpp>
#include <tmux_cxx/session/session_event.hpp>
#include <tmux_cxx/session/session_event_stream.hpp>
#include <tmux_cxx/session/session_observation.hpp>
#include <tmux_cxx/session/session_snapshot.hpp>
#include <tmux_cxx/session/session_window_selection_snapshot.hpp>
#include <tmux_cxx/tmux_error.hpp>
#include <tmux_cxx/window/layout_preset.hpp>
#include <tmux_cxx/window/operations/set_window_option.hpp>
#include <tmux_cxx/window/window_layout_snapshot.hpp>
#include <tmux_cxx/window/window_options_snapshot.hpp>
#include <tmux_cxx/window/window_snapshot.hpp>
#include <tmux_cxx/window/window_zoom_snapshot.hpp>
#include <tmux_cxx/window_link/window_link_snapshot.hpp>

#include <memory>
#include <stop_token>
#include <vector>

namespace tmux_cxx {
class NativeServerChannel;
namespace protocol::native {
class NativePayloadWriter;
}
/** @brief Control a persistent C++ server through shared native admission without owning sessions.
 * @ingroup connections */
class ServerConnection {
  public:
    /** @brief Bind native requests to the named server endpoint without starting a daemon. */
    explicit ServerConnection(std::string socket_path);
    /** @brief Release one local channel reference without destroying persistent tmux entities. */
    ~ServerConnection();
    /** @brief Prevent copying request-admission and server-identity state. */
    ServerConnection(const ServerConnection &) = delete;
    /** @brief Prevent replacing request-admission state through copy assignment. */
    ServerConnection &operator=(const ServerConnection &) = delete;
    /** @brief Bind existing connection methods to one independently cancellable request scope.
     *
     * @pre Fresh scope per logical submission; negotiation and gap recovery share its deadline. */
    std::unique_ptr<ServerConnection>
    scoped_request(std::shared_ptr<NativeRequestScope> scope) const;
    /** @brief Copy the pinned server identity without sending a request. */
    std::string observed_server_instance();
    /** @brief Copy startup progress and retained causes without consuming them. */
    Result<StartupConfigurationSnapshot> startup_configuration();
    /** @brief Replace a key binding on the connected server after complete body validation.
     * @see tmux_cxx::Server::bind_key for grammar, limits, and retained definitions. */
    Result<void> bind_key(std::string table, std::string key, std::string command_text,
                          std::optional<std::string> note = std::nullopt);
    /** @brief Remove one key on the connected server and report whether it existed. */
    Result<bool> unbind_key(std::string table, std::string key);
    /** @brief Remove a named table and reset clients selecting that exact table object. */
    Result<bool> remove_key_table(std::string table);
    /** @brief Copy the connected server's current named tables and command bodies. */
    Result<KeyTablesSnapshot> key_tables();
    /** @brief Select an existing table for one attached client on the connected server. */
    Result<void> select_client_key_table(ClientId client, std::string table);
    /** @brief Assign a local hook on the connected server; absent text creates an empty override.
     * @see tmux_cxx::Server::set_hook for command grammar and atomic replacement. */
    Result<void> set_hook(HookOwner owner, std::string name,
                          std::optional<std::string> command_text);
    /** @brief Append a hook body on the connected server and return its first free local index. */
    Result<std::uint32_t> append_hook(HookOwner owner, std::string name, std::string command_text);
    /** @brief Replace one hook member on the connected server after complete body validation. */
    Result<void> set_hook_member(HookOwner owner, std::string name, std::uint32_t index,
                                 std::string command_text);
    /** @brief Remove a hook member on the connected server and report whether it existed. */
    Result<bool> remove_hook_member(HookOwner owner, std::string name, std::uint32_t index);
    /** @brief Restore hook inheritance on the connected server and report whether an override
     * existed. */
    Result<bool> unset_hook(HookOwner owner, std::string name);
    /** @brief Inspect supported hooks and local overrides on the connected server.
     * @see tmux_cxx::Server::hooks for inheritance and snapshot ownership. */
    Result<HookTableSnapshot> hooks(HookOwner owner);
    /** @brief Read retained hook failures and cumulative losses from the connected server.
     * @see tmux_cxx::Server::hook_diagnostics for retention and completion semantics. */
    Result<HookDiagnosticsSnapshot> hook_diagnostics();
    /** @brief Create a persistent PTY-backed session with a valid UTF-8 name on the connected
     * server.
     *
     * @see tmux_cxx::Server::create_session for shared name constraints. */
    Result<SessionSnapshot> create_session(std::string name, std::string command = "/bin/sh");
    /** @brief Materialize session values from the connected server. */
    Result<std::vector<SessionSnapshot>> sessions();
    /** @brief Materialize sessions and the first committed event after their snapshot boundary. */
    Result<SessionObservation> observe_sessions();
    /** @brief Establish an atomic session baseline and an independently cancellable event stream.
     */
    Result<SessionEventStream> subscribe_sessions();
    /** @brief Read retained committed events from an owner-qualified cursor. */
    Result<SessionEventBatch> read_session_events(SessionEventCursor cursor);
    /** @brief Await retained events for 1..750 milliseconds, returning an empty batch on expiry. */
    Result<SessionEventBatch> wait_session_events(SessionEventCursor cursor,
                                                  std::uint32_t timeout_ms = 500);
    /** @brief Rename a session resolved against the current server instance. */
    Result<void> rename_session(SessionId session, std::string name);
    /** @brief Explicitly remove a session; closing this connection never invokes this operation. */
    Result<void> kill_session(SessionId session);
    /** @brief Materialize connection-lifetime clients in stable identity order. */
    Result<std::vector<ClientSnapshot>> clients();
    /** @brief Copy one stock client's selected wire profile, evidence, support, and limits. */
    Result<protocol::tmux::StockConnectionCompatibility>
    stock_client_compatibility(ClientId client);
    /** @brief Attach an identified ordinary client to a retained session. */
    Result<ClientSnapshot> attach_client(ClientId client, SessionId session);
    /** @brief End one client's attachment while retaining both client and session. */
    Result<ClientSnapshot> detach_client(ClientId client);
    /** @brief Remeasure an attached client's retained TTY and resize its selected window. */
    Result<ClientSnapshot> resize_client(ClientId client);
    /** @brief Link a shared window at an unused index in the destination session. */
    Result<WindowLinkSnapshot> link_window(WindowId window, SessionId session, std::uint32_t index);
    /** @brief Remove one window membership while preserving windows retained by other memberships.
     */
    Result<void> unlink_window(WindowLinkId window_link);
    /** @brief Materialize a session's window memberships in index order. */
    Result<std::vector<WindowLinkSnapshot>> window_links(SessionId session);
    /** @brief Copy session-owned current and previous memberships through one scoped native query.
     */
    Result<SessionWindowSelectionSnapshot> session_window_selection(SessionId session);
    /** @brief Copy complete and visible tmux layout strings without changing shared window
     * geometry. */
    Result<WindowLayoutSnapshot> window_layout(WindowId window);
    /** @brief Observe primary history storage and completed program exit independently of pane
     * metadata. */
    Result<PaneStatusSnapshot> pane_status(PaneId pane);
    /** @brief Materialize shared window state independently of its session memberships. */
    Result<WindowSnapshot> window(WindowId window);
    /** @brief Copy a shared window's owner-qualified zoom target and metadata revision. */
    Result<WindowZoomSnapshot> window_zoom(WindowId window);
    /** @brief Rename a shared window while preserving every session membership and selection. */
    Result<WindowSnapshot> rename_window(WindowId window, std::string name);
    /** @brief Create a PTY-backed window at an unused session index without selecting it.
     *
     * @see tmux_cxx::Server::create_window for window name constraints. */
    Result<WindowLinkSnapshot> create_window(SessionId session, std::uint32_t index,
                                             std::string name, std::string command = "/bin/sh");
    /** @brief Select a window membership and return its owning session. */
    Result<SessionSnapshot> select_window(WindowLinkId window_link);
    /** @brief Select the session's next window index, wrapping after its final membership. */
    Result<SessionSnapshot> next_window(SessionId session);
    /** @brief Select the session's previous window index, wrapping before its first membership. */
    Result<SessionSnapshot> previous_window(SessionId session);
    /** @brief Arrange a shared window using a named tmux preset, preserving pane order and
     * selection.
     *
     * Changed preset intent advances window metadata; unchanged preset and partition preserve it.
     * Main sizes use defaults; configurable sizes and custom layouts are unsupported. */
    Result<WindowSnapshot> select_layout(WindowId window, WindowLayoutPreset preset);
    /** @brief Arrange the next named layout, choosing even-horizontal before any preset selection.
     */
    Result<WindowSnapshot> next_layout(WindowId window);
    /** @brief Arrange the previous named layout, choosing tiled before any preset selection. */
    Result<WindowSnapshot> previous_layout(WindowId window);
    /** @brief Assign a global window default or one shared window's explicit option override. */
    Result<void> set_window_option(WindowOptionTarget target, std::string name, std::string value);
    /** @brief Copy owner-qualified effective window options or their global defaults. */
    Result<WindowOptionsSnapshot> window_options(WindowOptionTarget target);
    /** @brief Split one pane, start its command, and optionally zoom the selected new pane. */
    Result<PaneSnapshot> split_pane(PaneId pane, PaneSplitOrientation orientation,
                                    std::string command = "/bin/sh", bool zoom_new_pane = false);
    /** @brief Move a pane border by cells, preserving window size and selection.
     *
     * Nonzero movement unzooms and clamps at subtree minima; zero preserves geometry and zoom. */
    Result<PaneSnapshot> resize_pane(PaneId pane, PaneResizeDirection direction,
                                     std::uint32_t cells = 1);
    /** @brief Request positive absolute columns then rows while preserving window size and
     * selection.
     *
     * Supply at least one dimension within INT_MAX; accepted sizing unzooms and clamps at subtree
     * minima. */
    Result<PaneSnapshot> resize_pane_to(PaneId pane,
                                        std::optional<std::uint32_t> columns = std::nullopt,
                                        std::optional<std::uint32_t> rows = std::nullopt);
    /** @brief Select a live pane, optionally transferring existing zoom to a different pane.
     *
     * Selecting the current pane preserves zoom; the flag never creates zoom in an unzoomed window.
     */
    Result<PaneSnapshot> select_pane(PaneId pane, bool preserve_zoom = false);
    /** @brief Toggle shared-window zoom; singletons stay unzoomed and unzooming retains selection.
     */
    Result<WindowZoomSnapshot> toggle_pane_zoom(PaneId pane);
    /** @brief Materialize a shared window's panes in logical pane order. */
    Result<std::vector<PaneSnapshot>> panes(WindowId window);
    /** @brief Store up to 256 KiB under an explicit server-global paste-buffer name. */
    Result<void> set_paste_buffer(std::string name, std::string bytes);
    /** @brief Create a nonempty automatic buffer, evicting the oldest automatic entry at capacity.
     *
     * Each buffer allows 256 KiB; at most 50 automatic buffers remain. */
    Result<std::optional<PasteBufferSnapshot>> add_paste_buffer(std::string bytes);
    /** @brief Copy named and automatic buffer metadata in newest-first storage order. */
    Result<std::vector<PasteBufferSnapshot>> paste_buffers();
    /** @brief Copy arbitrary bytes from one explicitly named server-global paste buffer. */
    Result<std::string> read_paste_buffer(std::string name);
    /** @brief Delete one explicitly named server-global paste buffer. */
    Result<void> delete_paste_buffer(std::string name);
    /** @brief Queue one named buffer for a pane using tmux's default line separator. */
    Result<void> paste_buffer_into_pane(std::string name, PaneId pane);
    /** @brief Queue the newest automatic buffer for a live pane; an empty automatic store adds no
     * input. */
    Result<void> paste_top_buffer(PaneId pane);
    /** @brief Queue up to 64 KiB of input; accepted bytes may be delivered after completion.
     *
     * Backpressure rejects all request bytes before effects. */
    Result<void> send_pane_input(PaneId pane, std::string bytes);
    /** @brief Read retained raw pane output and report discarded history as a gap. */
    Result<std::string> read_pane_output(PaneId pane);
    /** @brief Copy pane text with terminal freshness and program-input state, separately from raw
     * bytes. */
    Result<PaneTextSnapshot> read_pane_text(PaneId pane);
    /** @brief Freeze retained pane backing; re-entry preserves the existing mode and selection. */
    Result<void> enter_copy_mode(PaneId pane);
    /** @brief Move a frozen cursor by relative cells; zero count preserves mode state. */
    Result<void> move_copy_cursor(PaneId pane, CopyCursorDirection direction,
                                  std::uint32_t count = 1);
    /** @brief Move a frozen cursor to an uncounted logical-line or history boundary. */
    Result<void> move_copy_cursor_to(PaneId pane, CopyCursorDestination destination);
    /** @brief Scroll frozen backing by line or page steps; zero count preserves mode state. */
    Result<void> scroll_copy_mode(PaneId pane, CopyScrollMotion motion, std::uint32_t count = 1);
    /** @brief Begin character selection at the current frozen cursor. */
    Result<void> begin_copy_selection(PaneId pane);
    /** @brief Clear selection and clip its cursor using current window keys. */
    Result<void> clear_copy_selection(PaneId pane);
    /** @brief Store selected cells as an automatic buffer before clearing selection or leaving copy
     * mode. */
    Result<std::optional<PasteBufferSnapshot>> copy_selection(
        PaneId pane,
        CopySelectionDisposition disposition = CopySelectionDisposition::clear_selection);
    /** @brief Leave copy mode for the live program display; inactive panes stay unchanged. */
    Result<void> cancel_copy_mode(PaneId pane);
    /** @brief Copy owner-qualified mode state and display freshness, including inactive
     * observations. */
    Result<CopyModeSnapshot> copy_mode(PaneId pane);
    /** @brief Await a nonempty byte pattern with a deadline of 1..750 milliseconds. */
    Result<std::string> wait_pane_output(PaneId pane, std::string needle,
                                         std::uint32_t timeout_ms = 500);
    /** @brief Consume a remembered named signal or await one for 1..750 milliseconds. */
    Result<void> wait_for_signal(std::string channel, std::uint32_t timeout_ms = 750);
    /** @brief Signal a server-global named channel, waking waiters or remembering the transition.
     */
    Result<void> signal_wait_channel(std::string channel);
    /** @brief Acquire a server-global named lock within 1..750 milliseconds; closing does not
     * unlock it. */
    Result<void> lock_wait_channel(std::string channel, std::uint32_t timeout_ms = 750);
    /** @brief Release a server-global named lock explicitly, transferring it to a queued contender.
     */
    Result<void> unlock_wait_channel(std::string channel);
    /** @brief Close this facade's request admission while preserving persistent sessions.
     *
     * Scoped views cancel their request; ordinary connections close shared channel admission. */
    void close();

  private:
    /** @brief Share an existing native channel with one session-event stream. */
    explicit ServerConnection(std::shared_ptr<NativeServerChannel> channel,
                              std::shared_ptr<NativeRequestScope> scope = {});
    /** @brief Forward existing native adapters under this facade's retained request scope. */
    Result<protocol::Bytes> invoke_operation(protocol::native::OperationDescription operation,
                                             protocol::native::NativePayloadWriter arguments,
                                             std::stop_token stop_token = {},
                                             std::uint64_t additional_capabilities = 0);
    /** @brief Observe sessions unless the caller cancels its scoped native request. */
    Result<SessionObservation> observe_sessions_until_cancelled(std::stop_token stop_token);
    /** @brief Await session events unless the caller cancels its scoped native request. */
    Result<SessionEventBatch> wait_session_events_until_cancelled(SessionEventCursor cursor,
                                                                  std::uint32_t timeout_ms,
                                                                  std::stop_token stop_token);
    friend class SessionEventStream;
    std::shared_ptr<NativeServerChannel>
        channel_; ///< Shared native admission, negotiation, and observed server identity.
    std::shared_ptr<NativeRequestScope>
        request_scope_; ///< Optional per-submission cancellation and deadline.
};
} // namespace tmux_cxx
