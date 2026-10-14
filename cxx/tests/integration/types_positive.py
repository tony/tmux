from tmux_cxx import (
    AsyncSessionEventStream,
    CopyCursorDestination,
    CopyCursorDirection,
    CopyModeSnapshot,
    CopyModeStateSnapshot,
    CopyPosition,
    CopyScrollMotion,
    CopySelectionDisposition,
    CopySelectionSnapshot,
    PaneResizeDirection,
    PaneSnapshot,
    PaneSplitOrientation,
    PasteBufferSnapshot,
    ServerConnection,
    SessionEventGap,
    SessionEventRecord,
    SessionEventStream,
    SessionEventStreamItem,
    SessionObservation,
    SessionSnapshot,
    StockConnectionCompatibility,
    WindowLayoutPreset,
    WindowModeKeys,
    WindowOptionsSnapshot,
    WindowSnapshot,
    WindowZoomSnapshot,
)


async def consume_session_events(client: ServerConnection) -> None:
    """Type-check Python's asynchronous session stream and disposal surface."""
    stream: AsyncSessionEventStream = await client.subscribe_sessions_async()
    event: SessionEventStreamItem | None = await stream.next()
    async for observed in stream.events():
        item: SessionEventStreamItem = observed
        del item
        break
    await stream.aclose()
    del event


def consumer(client: ServerConnection) -> SessionSnapshot:
    """Exercise typed snapshots, raw bytes, identities, and mutations without coercion."""
    created: SessionSnapshot = client.create_session("typed", "/bin/sh")
    pane: int = created.pane
    client.send_pane_input(pane, b"printf ok\\n\n")
    output: bytes = client.read_pane_output(pane)
    assert output is not None
    sessions: list[SessionSnapshot] = client.sessions()
    stream: SessionEventStream = client.subscribe_sessions()
    baseline: SessionObservation = stream.initial
    event: SessionEventRecord | SessionEventGap | None = stream.next()
    compatibility: StockConnectionCompatibility = client.stock_client_compatibility(1)
    client.rename_session(created.id, "next")
    renamed_window: WindowSnapshot = client.rename_window(created.window, "typed-window")
    assert renamed_window.name
    arranged: WindowSnapshot = client.select_layout(created.window, WindowLayoutPreset.TILED)
    assert arranged.pane == pane
    zoom: WindowZoomSnapshot = client.toggle_pane_zoom(pane)
    observed_zoom: WindowZoomSnapshot = client.window_zoom(created.window)
    zoom_owner: str = observed_zoom.server_instance
    zoom_window: int = observed_zoom.window
    zoom_pane: int | None = observed_zoom.pane
    zoom_revision: int = observed_zoom.revision
    client.select_pane(pane, preserve_zoom=True)
    client.select_pane(pane, False)
    client.split_pane(pane, PaneSplitOrientation.LEFT_RIGHT, zoom_new_pane=True)
    assert zoom.window == zoom_window and zoom_owner and zoom_revision > 0
    assert zoom_pane is None or zoom_pane > 0
    next_layout: WindowSnapshot = client.next_layout(created.window)
    previous_layout: WindowSnapshot = client.previous_layout(created.window)
    assert next_layout.id == previous_layout.id == created.window
    client.set_window_option(None, "mode-keys", "vi")
    client.set_window_option(created.window, "mode-keys", "emacs")
    window_options: WindowOptionsSnapshot = client.window_options(created.window)
    mode_keys: WindowModeKeys = window_options.mode_keys
    window_id: int | None = window_options.window
    assert mode_keys == WindowModeKeys.EMACS and window_id == created.window
    assert client.window_options(None).server_instance
    client.enter_copy_mode(pane)
    client.move_copy_cursor(pane, CopyCursorDirection.RIGHT, 2)
    client.move_copy_cursor_to(pane, CopyCursorDestination.LINE_START)
    client.scroll_copy_mode(pane, CopyScrollMotion.PAGE_UP)
    client.begin_copy_selection(pane)
    copy_snapshot: CopyModeSnapshot = client.copy_mode(pane)
    copy_mode: CopyModeStateSnapshot | None = copy_snapshot.mode
    if copy_mode is not None:
        cursor: CopyPosition = copy_mode.cursor
        selection: CopySelectionSnapshot | None = copy_mode.selection
        display_revision: int = copy_snapshot.display_revision
        assert cursor.column >= 0 and display_revision > 0
        if selection is not None:
            anchor: CopyPosition = selection.anchor
            assert anchor.row >= 0
    copied: PasteBufferSnapshot | None = client.copy_selection(
        pane, CopySelectionDisposition.KEEP_SELECTION
    )
    client.clear_copy_selection(pane)
    client.copy_selection(pane)
    client.cancel_copy_mode(pane)
    assert copied is None or copied.automatic
    next_window: SessionSnapshot = client.next_window(created.id)
    previous_window: SessionSnapshot = client.previous_window(created.id)
    assert next_window.id == previous_window.id
    resized: PaneSnapshot = client.resize_pane(pane, PaneResizeDirection.RIGHT)
    absolute: PaneSnapshot = client.resize_pane_to(pane, columns=30, rows=8)
    client.resize_pane_to(pane, None, 8)
    client.resize_pane_to(pane, columns=30, rows=None)
    assert absolute.id == pane
    assert resized.id == pane
    automatic: PasteBufferSnapshot | None = client.add_paste_buffer(b"typed bytes")
    buffers: list[PasteBufferSnapshot] = client.paste_buffers()
    client.paste_top_buffer(pane)
    if automatic is not None:
        assert automatic.byte_count > 0 and automatic.automatic
        revision: int = automatic.revision
        assert revision > 0
    assert buffers is not None
    assert compatibility.profile
    assert baseline.next_event.server_instance
    if isinstance(event, SessionEventRecord):
        sequence: int = event.sequence
        assert sequence >= 0
    elif isinstance(event, SessionEventGap):
        missed: int = event.missed_from.next_sequence
        assert missed >= 0
    stream.close()
    return sessions[0]
