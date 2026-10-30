"""Generated typed asyncio control of the persistent C++ server; do not edit."""

from __future__ import annotations

from typing import Self

from ._native import (
    ClientSnapshot,
    CopyCursorDestination,
    CopyCursorDirection,
    CopyModeSnapshot,
    CopyScrollMotion,
    CopySelectionDisposition,
    GlobalSessionHooks,
    GlobalWindowHooks,
    HookDiagnosticsSnapshot,
    HookTableSnapshot,
    KeyTablesSnapshot,
    NativeRequestScope,
    PaneHooks,
    PaneResizeDirection,
    PaneSnapshot,
    PaneSplitOrientation,
    PaneStatusSnapshot,
    PaneTextSnapshot,
    PasteBufferSnapshot,
    ServerConnection,
    SessionEventBatch,
    SessionEventCursor,
    SessionEventStream,
    SessionHooks,
    SessionObservation,
    SessionSnapshot,
    SessionWindowSelectionSnapshot,
    StartupConfigurationSnapshot,
    StockConnectionCompatibility,
    WindowHooks,
    WindowLayoutPreset,
    WindowLayoutSnapshot,
    WindowLinkSnapshot,
    WindowOptionsSnapshot,
    WindowSnapshot,
    WindowZoomSnapshot,
)
from .async_request_scheduler import AsyncRequestScheduler
from .session_event_stream import AsyncSessionEventStream


class AsyncServerConnection:
    """Await typed native operations without owning persistent server entities."""

    __slots__ = ("_scheduler",)

    def __init__(
        self,
        socket: str,
        *,
        timeout_ms: int = 900,
        max_pending: int = 16,
        request_workers: int = 2,
        wait_workers: int = 2,
    ) -> None:
        """Configure a native endpoint and bounded workers without opening sockets."""
        self._scheduler = AsyncRequestScheduler(
            ServerConnection(socket),
            timeout_ms=timeout_ms,
            max_pending=max_pending,
            request_workers=request_workers,
            wait_workers=wait_workers,
        )

    async def hook_diagnostics(self) -> HookDiagnosticsSnapshot:
        """Read retained hook failures and cumulative losses from the connected server."""

        def invoke(scope: NativeRequestScope) -> HookDiagnosticsSnapshot:
            """Invoke hook.diagnostics through this request's native scope."""
            return self._scheduler.scoped_connection(scope).hook_diagnostics()

        return await self._scheduler.submit("hook.diagnostics", invoke, may_wait=False)

    async def bind_key(
        self, table: str, key: str, command_text: str, note: str | None = None
    ) -> None:
        """Replace a key binding on the connected server after complete body validation."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke key.bind through this request's native scope."""
            return self._scheduler.scoped_connection(scope).bind_key(table, key, command_text, note)

        return await self._scheduler.submit("key.bind", invoke, may_wait=False)

    async def unbind_key(self, table: str, key: str) -> bool:
        """Remove one key on the connected server and report whether it existed."""

        def invoke(scope: NativeRequestScope) -> bool:
            """Invoke key.unbind through this request's native scope."""
            return self._scheduler.scoped_connection(scope).unbind_key(table, key)

        return await self._scheduler.submit("key.unbind", invoke, may_wait=False)

    async def remove_key_table(self, table: str) -> bool:
        """Remove a named table and reset clients selecting that exact table object."""

        def invoke(scope: NativeRequestScope) -> bool:
            """Invoke key_table.remove through this request's native scope."""
            return self._scheduler.scoped_connection(scope).remove_key_table(table)

        return await self._scheduler.submit("key_table.remove", invoke, may_wait=False)

    async def key_tables(self) -> KeyTablesSnapshot:
        """Copy the connected server's current named tables and command bodies."""

        def invoke(scope: NativeRequestScope) -> KeyTablesSnapshot:
            """Invoke key_table.list through this request's native scope."""
            return self._scheduler.scoped_connection(scope).key_tables()

        return await self._scheduler.submit("key_table.list", invoke, may_wait=False)

    async def select_client_key_table(self, client: int, table: str) -> None:
        """Select an existing table for one attached client on the connected server."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke client.select_key_table through this request's native scope."""
            return self._scheduler.scoped_connection(scope).select_client_key_table(client, table)

        return await self._scheduler.submit("client.select_key_table", invoke, may_wait=False)

    async def set_hook(
        self,
        owner: GlobalSessionHooks | GlobalWindowHooks | SessionHooks | WindowHooks | PaneHooks,
        name: str,
        command_text: str | None,
    ) -> None:
        """Assign a local hook on the connected server; absent text creates an empty override."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke hook.set through this request's native scope."""
            return self._scheduler.scoped_connection(scope).set_hook(owner, name, command_text)

        return await self._scheduler.submit("hook.set", invoke, may_wait=False)

    async def append_hook(
        self,
        owner: GlobalSessionHooks | GlobalWindowHooks | SessionHooks | WindowHooks | PaneHooks,
        name: str,
        command_text: str,
    ) -> int:
        """Append a hook body on the connected server and return its first free local index."""

        def invoke(scope: NativeRequestScope) -> int:
            """Invoke hook.append through this request's native scope."""
            return self._scheduler.scoped_connection(scope).append_hook(owner, name, command_text)

        return await self._scheduler.submit("hook.append", invoke, may_wait=False)

    async def set_hook_member(
        self,
        owner: GlobalSessionHooks | GlobalWindowHooks | SessionHooks | WindowHooks | PaneHooks,
        name: str,
        index: int,
        command_text: str,
    ) -> None:
        """Replace one hook member on the connected server after complete body validation."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke hook.set_member through this request's native scope."""
            return self._scheduler.scoped_connection(scope).set_hook_member(
                owner, name, index, command_text
            )

        return await self._scheduler.submit("hook.set_member", invoke, may_wait=False)

    async def remove_hook_member(
        self,
        owner: GlobalSessionHooks | GlobalWindowHooks | SessionHooks | WindowHooks | PaneHooks,
        name: str,
        index: int,
    ) -> bool:
        """Remove a hook member on the connected server and report whether it existed."""

        def invoke(scope: NativeRequestScope) -> bool:
            """Invoke hook.remove_member through this request's native scope."""
            return self._scheduler.scoped_connection(scope).remove_hook_member(owner, name, index)

        return await self._scheduler.submit("hook.remove_member", invoke, may_wait=False)

    async def unset_hook(
        self,
        owner: GlobalSessionHooks | GlobalWindowHooks | SessionHooks | WindowHooks | PaneHooks,
        name: str,
    ) -> bool:
        """
        Restore hook inheritance on the connected server and report whether an override existed.
        """

        def invoke(scope: NativeRequestScope) -> bool:
            """Invoke hook.unset through this request's native scope."""
            return self._scheduler.scoped_connection(scope).unset_hook(owner, name)

        return await self._scheduler.submit("hook.unset", invoke, may_wait=False)

    async def hooks(
        self, owner: GlobalSessionHooks | GlobalWindowHooks | SessionHooks | WindowHooks | PaneHooks
    ) -> HookTableSnapshot:
        """Inspect supported hooks and local overrides on the connected server."""

        def invoke(scope: NativeRequestScope) -> HookTableSnapshot:
            """Invoke hook.list through this request's native scope."""
            return self._scheduler.scoped_connection(scope).hooks(owner)

        return await self._scheduler.submit("hook.list", invoke, may_wait=False)

    async def startup_configuration(self) -> StartupConfigurationSnapshot:
        """Copy startup progress and retained causes without consuming them."""

        def invoke(scope: NativeRequestScope) -> StartupConfigurationSnapshot:
            """Invoke server.startup_configuration through this request's native scope."""
            return self._scheduler.scoped_connection(scope).startup_configuration()

        return await self._scheduler.submit("server.startup_configuration", invoke, may_wait=False)

    async def create_session(self, name: str, command: str = "/bin/sh") -> SessionSnapshot:
        """
        Create a persistent PTY-backed session with a valid UTF-8 name on the connected server.
        """

        def invoke(scope: NativeRequestScope) -> SessionSnapshot:
            """Invoke session.create through this request's native scope."""
            return self._scheduler.scoped_connection(scope).create_session(name, command)

        return await self._scheduler.submit("session.create", invoke, may_wait=False)

    async def sessions(self) -> list[SessionSnapshot]:
        """Materialize session values from the connected server."""

        def invoke(scope: NativeRequestScope) -> list[SessionSnapshot]:
            """Invoke session.list through this request's native scope."""
            return self._scheduler.scoped_connection(scope).sessions()

        return await self._scheduler.submit("session.list", invoke, may_wait=False)

    async def session_window_selection(self, session: int) -> SessionWindowSelectionSnapshot:
        """Copy session-owned current and previous memberships through one scoped native query."""

        def invoke(scope: NativeRequestScope) -> SessionWindowSelectionSnapshot:
            """Invoke session.window_selection through this request's native scope."""
            return self._scheduler.scoped_connection(scope).session_window_selection(session)

        return await self._scheduler.submit("session.window_selection", invoke, may_wait=False)

    async def observe_sessions(self) -> SessionObservation:
        """Materialize sessions and the first committed event after their snapshot boundary."""

        def invoke(scope: NativeRequestScope) -> SessionObservation:
            """Invoke session.observe through this request's native scope."""
            return self._scheduler.scoped_connection(scope).observe_sessions()

        return await self._scheduler.submit("session.observe", invoke, may_wait=False)

    async def read_session_events(self, cursor: SessionEventCursor) -> SessionEventBatch:
        """Read retained committed events from an owner-qualified cursor."""

        def invoke(scope: NativeRequestScope) -> SessionEventBatch:
            """Invoke session.read_events through this request's native scope."""
            return self._scheduler.scoped_connection(scope).read_session_events(cursor)

        return await self._scheduler.submit("session.read_events", invoke, may_wait=False)

    async def wait_session_events(
        self, cursor: SessionEventCursor, timeout_ms: int = 500
    ) -> SessionEventBatch:
        """Await retained events for 1..750 milliseconds, returning an empty batch on expiry."""

        def invoke(scope: NativeRequestScope) -> SessionEventBatch:
            """Invoke session.wait_events through this request's native scope."""
            return self._scheduler.scoped_connection(scope).wait_session_events(cursor, timeout_ms)

        return await self._scheduler.submit("session.wait_events", invoke, may_wait=True)

    async def rename_session(self, id: int, name: str) -> None:
        """Rename a session resolved against the current server instance."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke session.rename through this request's native scope."""
            return self._scheduler.scoped_connection(scope).rename_session(id, name)

        return await self._scheduler.submit("session.rename", invoke, may_wait=False)

    async def kill_session(self, id: int) -> None:
        """Explicitly remove a session; closing this connection never invokes this operation."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke session.kill through this request's native scope."""
            return self._scheduler.scoped_connection(scope).kill_session(id)

        return await self._scheduler.submit("session.kill", invoke, may_wait=False)

    async def send_pane_input(self, pane: int, bytes: bytes) -> None:
        """Queue up to 64 KiB of input; accepted bytes may be delivered after completion."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke pane.send_input through this request's native scope."""
            return self._scheduler.scoped_connection(scope).send_pane_input(pane, bytes)

        return await self._scheduler.submit("pane.send_input", invoke, may_wait=False)

    async def read_pane_output(self, pane: int) -> bytes:
        """Read retained raw pane output and report discarded history as a gap."""

        def invoke(scope: NativeRequestScope) -> bytes:
            """Invoke pane.read_output through this request's native scope."""
            return self._scheduler.scoped_connection(scope).read_pane_output(pane)

        return await self._scheduler.submit("pane.read_output", invoke, may_wait=False)

    async def wait_pane_output(self, pane: int, needle: bytes, timeout_ms: int = 500) -> bytes:
        """Await a nonempty byte pattern with a deadline of 1..750 milliseconds."""

        def invoke(scope: NativeRequestScope) -> bytes:
            """Invoke pane.wait_output through this request's native scope."""
            return self._scheduler.scoped_connection(scope).wait_pane_output(
                pane, needle, timeout_ms
            )

        return await self._scheduler.submit("pane.wait_output", invoke, may_wait=True)

    async def link_window(self, window: int, session: int, index: int) -> WindowLinkSnapshot:
        """Link a shared window at an unused index in the destination session."""

        def invoke(scope: NativeRequestScope) -> WindowLinkSnapshot:
            """Invoke window.link through this request's native scope."""
            return self._scheduler.scoped_connection(scope).link_window(window, session, index)

        return await self._scheduler.submit("window.link", invoke, may_wait=False)

    async def unlink_window(self, id: int) -> None:
        """Remove one window membership while preserving windows retained by other memberships."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke window.unlink through this request's native scope."""
            return self._scheduler.scoped_connection(scope).unlink_window(id)

        return await self._scheduler.submit("window.unlink", invoke, may_wait=False)

    async def window_links(self, session: int) -> list[WindowLinkSnapshot]:
        """Materialize a session's window memberships in index order."""

        def invoke(scope: NativeRequestScope) -> list[WindowLinkSnapshot]:
            """Invoke window.list_links through this request's native scope."""
            return self._scheduler.scoped_connection(scope).window_links(session)

        return await self._scheduler.submit("window.list_links", invoke, may_wait=False)

    async def window(self, id: int) -> WindowSnapshot:
        """Materialize shared window state independently of its session memberships."""

        def invoke(scope: NativeRequestScope) -> WindowSnapshot:
            """Invoke window.read through this request's native scope."""
            return self._scheduler.scoped_connection(scope).window(id)

        return await self._scheduler.submit("window.read", invoke, may_wait=False)

    async def create_window(
        self, session: int, index: int, name: str, command: str = "/bin/sh"
    ) -> WindowLinkSnapshot:
        """Create a PTY-backed window at an unused session index without selecting it."""

        def invoke(scope: NativeRequestScope) -> WindowLinkSnapshot:
            """Invoke window.create through this request's native scope."""
            return self._scheduler.scoped_connection(scope).create_window(
                session, index, name, command
            )

        return await self._scheduler.submit("window.create", invoke, may_wait=False)

    async def select_window(self, window_link: int) -> SessionSnapshot:
        """Select a window membership and return its owning session."""

        def invoke(scope: NativeRequestScope) -> SessionSnapshot:
            """Invoke window.select through this request's native scope."""
            return self._scheduler.scoped_connection(scope).select_window(window_link)

        return await self._scheduler.submit("window.select", invoke, may_wait=False)

    async def rename_window(self, window: int, name: str) -> WindowSnapshot:
        """Rename a shared window while preserving every session membership and selection."""

        def invoke(scope: NativeRequestScope) -> WindowSnapshot:
            """Invoke window.rename through this request's native scope."""
            return self._scheduler.scoped_connection(scope).rename_window(window, name)

        return await self._scheduler.submit("window.rename", invoke, may_wait=False)

    async def next_window(self, session: int) -> SessionSnapshot:
        """Select the session's next window index, wrapping after its final membership."""

        def invoke(scope: NativeRequestScope) -> SessionSnapshot:
            """Invoke window.next through this request's native scope."""
            return self._scheduler.scoped_connection(scope).next_window(session)

        return await self._scheduler.submit("window.next", invoke, may_wait=False)

    async def select_layout(self, window: int, preset: WindowLayoutPreset) -> WindowSnapshot:
        """
        Arrange a shared window using a named tmux preset, preserving pane order and selection.
        """

        def invoke(scope: NativeRequestScope) -> WindowSnapshot:
            """Invoke window.select_layout through this request's native scope."""
            return self._scheduler.scoped_connection(scope).select_layout(window, preset)

        return await self._scheduler.submit("window.select_layout", invoke, may_wait=False)

    async def next_layout(self, window: int) -> WindowSnapshot:
        """Arrange the next named layout, choosing even-horizontal before any preset selection."""

        def invoke(scope: NativeRequestScope) -> WindowSnapshot:
            """Invoke window.next_layout through this request's native scope."""
            return self._scheduler.scoped_connection(scope).next_layout(window)

        return await self._scheduler.submit("window.next_layout", invoke, may_wait=False)

    async def previous_layout(self, window: int) -> WindowSnapshot:
        """Arrange the previous named layout, choosing tiled before any preset selection."""

        def invoke(scope: NativeRequestScope) -> WindowSnapshot:
            """Invoke window.previous_layout through this request's native scope."""
            return self._scheduler.scoped_connection(scope).previous_layout(window)

        return await self._scheduler.submit("window.previous_layout", invoke, may_wait=False)

    async def previous_window(self, session: int) -> SessionSnapshot:
        """Select the session's previous window index, wrapping before its first membership."""

        def invoke(scope: NativeRequestScope) -> SessionSnapshot:
            """Invoke window.previous through this request's native scope."""
            return self._scheduler.scoped_connection(scope).previous_window(session)

        return await self._scheduler.submit("window.previous", invoke, may_wait=False)

    async def read_pane_text(self, id: int) -> PaneTextSnapshot:
        """
        Copy pane text with terminal freshness and program-input state, separately from raw bytes.
        """

        def invoke(scope: NativeRequestScope) -> PaneTextSnapshot:
            """Invoke pane.read_text through this request's native scope."""
            return self._scheduler.scoped_connection(scope).read_pane_text(id)

        return await self._scheduler.submit("pane.read_text", invoke, may_wait=False)

    async def clients(self) -> list[ClientSnapshot]:
        """Materialize connection-lifetime clients in stable identity order."""

        def invoke(scope: NativeRequestScope) -> list[ClientSnapshot]:
            """Invoke client.list through this request's native scope."""
            return self._scheduler.scoped_connection(scope).clients()

        return await self._scheduler.submit("client.list", invoke, may_wait=False)

    async def attach_client(self, client: int, session: int) -> ClientSnapshot:
        """Attach an identified ordinary client to a retained session."""

        def invoke(scope: NativeRequestScope) -> ClientSnapshot:
            """Invoke client.attach through this request's native scope."""
            return self._scheduler.scoped_connection(scope).attach_client(client, session)

        return await self._scheduler.submit("client.attach", invoke, may_wait=False)

    async def detach_client(self, client: int) -> ClientSnapshot:
        """End one client's attachment while retaining both client and session."""

        def invoke(scope: NativeRequestScope) -> ClientSnapshot:
            """Invoke client.detach through this request's native scope."""
            return self._scheduler.scoped_connection(scope).detach_client(client)

        return await self._scheduler.submit("client.detach", invoke, may_wait=False)

    async def resize_client(self, client: int) -> ClientSnapshot:
        """Remeasure an attached client's retained TTY and resize its selected window."""

        def invoke(scope: NativeRequestScope) -> ClientSnapshot:
            """Invoke client.resize through this request's native scope."""
            return self._scheduler.scoped_connection(scope).resize_client(client)

        return await self._scheduler.submit("client.resize", invoke, may_wait=False)

    async def stock_client_compatibility(self, client: int) -> StockConnectionCompatibility:
        """Copy one stock client's selected wire profile, evidence, support, and limits."""

        def invoke(scope: NativeRequestScope) -> StockConnectionCompatibility:
            """Invoke client.read_stock_compatibility through this request's native scope."""
            return self._scheduler.scoped_connection(scope).stock_client_compatibility(client)

        return await self._scheduler.submit(
            "client.read_stock_compatibility", invoke, may_wait=False
        )

    async def split_pane(
        self,
        pane: int,
        orientation: PaneSplitOrientation,
        command: str = "/bin/sh",
        zoom_new_pane: bool = False,
    ) -> PaneSnapshot:
        """Split one pane, start its command, and optionally zoom the selected new pane."""

        def invoke(scope: NativeRequestScope) -> PaneSnapshot:
            """Invoke pane.split through this request's native scope."""
            return self._scheduler.scoped_connection(scope).split_pane(
                pane, orientation, command, zoom_new_pane
            )

        return await self._scheduler.submit("pane.split", invoke, may_wait=False)

    async def panes(self, window: int) -> list[PaneSnapshot]:
        """Materialize a shared window's panes in logical pane order."""

        def invoke(scope: NativeRequestScope) -> list[PaneSnapshot]:
            """Invoke pane.list through this request's native scope."""
            return self._scheduler.scoped_connection(scope).panes(window)

        return await self._scheduler.submit("pane.list", invoke, may_wait=False)

    async def resize_pane(
        self, pane: int, direction: PaneResizeDirection, cells: int = 1
    ) -> PaneSnapshot:
        """Move a pane border by cells, preserving window size and selection."""

        def invoke(scope: NativeRequestScope) -> PaneSnapshot:
            """Invoke pane.resize through this request's native scope."""
            return self._scheduler.scoped_connection(scope).resize_pane(pane, direction, cells)

        return await self._scheduler.submit("pane.resize", invoke, may_wait=False)

    async def resize_pane_to(
        self, pane: int, columns: int | None = None, rows: int | None = None
    ) -> PaneSnapshot:
        """
        Request positive absolute columns then rows while preserving window size and selection.
        """

        def invoke(scope: NativeRequestScope) -> PaneSnapshot:
            """Invoke pane.resize_to through this request's native scope."""
            return self._scheduler.scoped_connection(scope).resize_pane_to(pane, columns, rows)

        return await self._scheduler.submit("pane.resize_to", invoke, may_wait=False)

    async def select_pane(self, pane: int, preserve_zoom: bool = False) -> PaneSnapshot:
        """Select a live pane, optionally transferring existing zoom to a different pane."""

        def invoke(scope: NativeRequestScope) -> PaneSnapshot:
            """Invoke pane.select through this request's native scope."""
            return self._scheduler.scoped_connection(scope).select_pane(pane, preserve_zoom)

        return await self._scheduler.submit("pane.select", invoke, may_wait=False)

    async def toggle_pane_zoom(self, pane: int) -> WindowZoomSnapshot:
        """Toggle shared-window zoom; singletons stay unzoomed and unzooming retains selection."""

        def invoke(scope: NativeRequestScope) -> WindowZoomSnapshot:
            """Invoke pane.toggle_zoom through this request's native scope."""
            return self._scheduler.scoped_connection(scope).toggle_pane_zoom(pane)

        return await self._scheduler.submit("pane.toggle_zoom", invoke, may_wait=False)

    async def window_zoom(self, window: int) -> WindowZoomSnapshot:
        """Copy a shared window's owner-qualified zoom target and metadata revision."""

        def invoke(scope: NativeRequestScope) -> WindowZoomSnapshot:
            """Invoke window.zoom through this request's native scope."""
            return self._scheduler.scoped_connection(scope).window_zoom(window)

        return await self._scheduler.submit("window.zoom", invoke, may_wait=False)

    async def window_layout(self, window: int) -> WindowLayoutSnapshot:
        """Copy complete and visible tmux layout strings without changing shared window geometry."""

        def invoke(scope: NativeRequestScope) -> WindowLayoutSnapshot:
            """Invoke window.layout through this request's native scope."""
            return self._scheduler.scoped_connection(scope).window_layout(window)

        return await self._scheduler.submit("window.layout", invoke, may_wait=False)

    async def pane_status(self, pane: int) -> PaneStatusSnapshot:
        """
        Observe primary history storage and completed program exit independently of pane metadata.
        """

        def invoke(scope: NativeRequestScope) -> PaneStatusSnapshot:
            """Invoke pane.status through this request's native scope."""
            return self._scheduler.scoped_connection(scope).pane_status(pane)

        return await self._scheduler.submit("pane.status", invoke, may_wait=False)

    async def set_paste_buffer(self, name: str, bytes: bytes) -> None:
        """Store up to 256 KiB under an explicit server-global paste-buffer name."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke paste_buffer.set through this request's native scope."""
            return self._scheduler.scoped_connection(scope).set_paste_buffer(name, bytes)

        return await self._scheduler.submit("paste_buffer.set", invoke, may_wait=False)

    async def read_paste_buffer(self, name: str) -> bytes:
        """Copy arbitrary bytes from one explicitly named server-global paste buffer."""

        def invoke(scope: NativeRequestScope) -> bytes:
            """Invoke paste_buffer.read through this request's native scope."""
            return self._scheduler.scoped_connection(scope).read_paste_buffer(name)

        return await self._scheduler.submit("paste_buffer.read", invoke, may_wait=False)

    async def delete_paste_buffer(self, name: str) -> None:
        """Delete one explicitly named server-global paste buffer."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke paste_buffer.delete through this request's native scope."""
            return self._scheduler.scoped_connection(scope).delete_paste_buffer(name)

        return await self._scheduler.submit("paste_buffer.delete", invoke, may_wait=False)

    async def paste_buffer_into_pane(self, name: str, pane: int) -> None:
        """Queue one named buffer for a pane using tmux's default line separator."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke paste_buffer.paste_into_pane through this request's native scope."""
            return self._scheduler.scoped_connection(scope).paste_buffer_into_pane(name, pane)

        return await self._scheduler.submit("paste_buffer.paste_into_pane", invoke, may_wait=False)

    async def add_paste_buffer(self, bytes: bytes) -> PasteBufferSnapshot | None:
        """Create a nonempty automatic buffer, evicting the oldest automatic entry at capacity."""

        def invoke(scope: NativeRequestScope) -> PasteBufferSnapshot | None:
            """Invoke paste_buffer.add through this request's native scope."""
            return self._scheduler.scoped_connection(scope).add_paste_buffer(bytes)

        return await self._scheduler.submit("paste_buffer.add", invoke, may_wait=False)

    async def paste_buffers(self) -> list[PasteBufferSnapshot]:
        """Copy named and automatic buffer metadata in newest-first storage order."""

        def invoke(scope: NativeRequestScope) -> list[PasteBufferSnapshot]:
            """Invoke paste_buffer.list through this request's native scope."""
            return self._scheduler.scoped_connection(scope).paste_buffers()

        return await self._scheduler.submit("paste_buffer.list", invoke, may_wait=False)

    async def paste_top_buffer(self, pane: int) -> None:
        """
        Queue the newest automatic buffer for a live pane; an empty automatic store adds no input.
        """

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke paste_buffer.paste_top through this request's native scope."""
            return self._scheduler.scoped_connection(scope).paste_top_buffer(pane)

        return await self._scheduler.submit("paste_buffer.paste_top", invoke, may_wait=False)

    async def set_window_option(self, target: int | None, name: str, value: str) -> None:
        """Assign a global window default or one shared window's explicit option override."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke window.set_option through this request's native scope."""
            return self._scheduler.scoped_connection(scope).set_window_option(target, name, value)

        return await self._scheduler.submit("window.set_option", invoke, may_wait=False)

    async def window_options(self, target: int | None) -> WindowOptionsSnapshot:
        """Copy owner-qualified effective window options or their global defaults."""

        def invoke(scope: NativeRequestScope) -> WindowOptionsSnapshot:
            """Invoke window.options through this request's native scope."""
            return self._scheduler.scoped_connection(scope).window_options(target)

        return await self._scheduler.submit("window.options", invoke, may_wait=False)

    async def enter_copy_mode(self, pane: int) -> None:
        """Freeze retained pane backing; re-entry preserves the existing mode and selection."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke pane.enter_copy_mode through this request's native scope."""
            return self._scheduler.scoped_connection(scope).enter_copy_mode(pane)

        return await self._scheduler.submit("pane.enter_copy_mode", invoke, may_wait=False)

    async def move_copy_cursor(
        self, pane: int, direction: CopyCursorDirection, count: int = 1
    ) -> None:
        """Move a frozen cursor by relative cells; zero count preserves mode state."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke pane.move_copy_cursor through this request's native scope."""
            return self._scheduler.scoped_connection(scope).move_copy_cursor(pane, direction, count)

        return await self._scheduler.submit("pane.move_copy_cursor", invoke, may_wait=False)

    async def move_copy_cursor_to(self, pane: int, destination: CopyCursorDestination) -> None:
        """Move a frozen cursor to an uncounted logical-line or history boundary."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke pane.move_copy_cursor_to through this request's native scope."""
            return self._scheduler.scoped_connection(scope).move_copy_cursor_to(pane, destination)

        return await self._scheduler.submit("pane.move_copy_cursor_to", invoke, may_wait=False)

    async def scroll_copy_mode(self, pane: int, motion: CopyScrollMotion, count: int = 1) -> None:
        """Scroll frozen backing by line or page steps; zero count preserves mode state."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke pane.scroll_copy_mode through this request's native scope."""
            return self._scheduler.scoped_connection(scope).scroll_copy_mode(pane, motion, count)

        return await self._scheduler.submit("pane.scroll_copy_mode", invoke, may_wait=False)

    async def begin_copy_selection(self, pane: int) -> None:
        """Begin character selection at the current frozen cursor."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke pane.begin_copy_selection through this request's native scope."""
            return self._scheduler.scoped_connection(scope).begin_copy_selection(pane)

        return await self._scheduler.submit("pane.begin_copy_selection", invoke, may_wait=False)

    async def clear_copy_selection(self, pane: int) -> None:
        """Clear selection and clip its cursor using current window keys."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke pane.clear_copy_selection through this request's native scope."""
            return self._scheduler.scoped_connection(scope).clear_copy_selection(pane)

        return await self._scheduler.submit("pane.clear_copy_selection", invoke, may_wait=False)

    async def copy_selection(
        self,
        pane: int,
        disposition: CopySelectionDisposition = CopySelectionDisposition.CLEAR_SELECTION,
    ) -> PasteBufferSnapshot | None:
        """
        Store selected cells as an automatic buffer before clearing selection or leaving copy mode.
        """

        def invoke(scope: NativeRequestScope) -> PasteBufferSnapshot | None:
            """Invoke pane.copy_selection through this request's native scope."""
            return self._scheduler.scoped_connection(scope).copy_selection(pane, disposition)

        return await self._scheduler.submit("pane.copy_selection", invoke, may_wait=False)

    async def cancel_copy_mode(self, pane: int) -> None:
        """Leave copy mode for the live program display; inactive panes stay unchanged."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke pane.cancel_copy_mode through this request's native scope."""
            return self._scheduler.scoped_connection(scope).cancel_copy_mode(pane)

        return await self._scheduler.submit("pane.cancel_copy_mode", invoke, may_wait=False)

    async def copy_mode(self, pane: int) -> CopyModeSnapshot:
        """
        Copy owner-qualified mode state and display freshness, including inactive observations.
        """

        def invoke(scope: NativeRequestScope) -> CopyModeSnapshot:
            """Invoke pane.copy_mode through this request's native scope."""
            return self._scheduler.scoped_connection(scope).copy_mode(pane)

        return await self._scheduler.submit("pane.copy_mode", invoke, may_wait=False)

    async def wait_for_signal(self, channel: str, timeout_ms: int = 750) -> None:
        """Consume a remembered named signal or await one for 1..750 milliseconds."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke wait_channel.wait through this request's native scope."""
            return self._scheduler.scoped_connection(scope).wait_for_signal(channel, timeout_ms)

        return await self._scheduler.submit("wait_channel.wait", invoke, may_wait=True)

    async def signal_wait_channel(self, channel: str) -> None:
        """Signal a server-global named channel, waking waiters or remembering the transition."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke wait_channel.signal through this request's native scope."""
            return self._scheduler.scoped_connection(scope).signal_wait_channel(channel)

        return await self._scheduler.submit("wait_channel.signal", invoke, may_wait=False)

    async def lock_wait_channel(self, channel: str, timeout_ms: int = 750) -> None:
        """
        Acquire a server-global named lock within 1..750 milliseconds; closing does not unlock it.
        """

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke wait_channel.lock through this request's native scope."""
            return self._scheduler.scoped_connection(scope).lock_wait_channel(channel, timeout_ms)

        return await self._scheduler.submit("wait_channel.lock", invoke, may_wait=True)

    async def unlock_wait_channel(self, channel: str) -> None:
        """Release a server-global named lock explicitly, transferring it to a queued contender."""

        def invoke(scope: NativeRequestScope) -> None:
            """Invoke wait_channel.unlock through this request's native scope."""
            return self._scheduler.scoped_connection(scope).unlock_wait_channel(channel)

        return await self._scheduler.submit("wait_channel.unlock", invoke, may_wait=False)

    async def subscribe_sessions(self) -> AsyncSessionEventStream:
        """Establish an atomic session baseline and an independently cancellable event stream."""

        def invoke(scope: NativeRequestScope) -> SessionEventStream:
            """Establish an observer independent of its creation request scope."""
            return self._scheduler.scoped_connection(scope).subscribe_sessions()

        native = await self._scheduler.submit(
            "session.observe", invoke, abandon=SessionEventStream.close
        )
        return AsyncSessionEventStream(native, scheduler=self._scheduler)

    def close(self) -> None:
        """Stop request admission and signal owned work without joining workers."""
        self._scheduler.close()

    async def aclose(self) -> None:
        """Drain native requests and delivery through repeated caller cancellation."""
        await self._scheduler.aclose()

    async def __aenter__(self) -> Self:
        """Bind this connection to the current event loop without starting a daemon."""
        self._scheduler.bind_loop()
        return self

    async def __aexit__(
        self,
        exc_type: object | None,
        exc_value: object | None,
        traceback: object | None,
    ) -> None:
        """Drain work while preserving the context exception and persistent sessions."""
        await self.aclose()
