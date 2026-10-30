from tmux_cxx import (
    AsyncServerConnection,
    AsyncSessionEventStream,
    ClientSnapshot,
    CommandHookSnapshot,
    CommandOutputSource,
    CopyCursorDestination,
    CopyCursorDirection,
    CopyModeSnapshot,
    CopyModeSource,
    CopyModeStateSnapshot,
    CopyPosition,
    CopyScrollMotion,
    CopySelectionDisposition,
    CopySelectionSnapshot,
    GlobalSessionHooks,
    HookDiagnosticsSnapshot,
    HookOwner,
    HookScope,
    HookSubjectSnapshot,
    HookTableSnapshot,
    KeyBindingSnapshot,
    KeyTableSnapshot,
    KeyTablesSnapshot,
    NativeRequestEffects,
    PaneResizeDirection,
    PaneSnapshot,
    PaneSplitOrientation,
    PaneStatusSnapshot,
    PaneTextSnapshot,
    PasteBufferSnapshot,
    ProgramHistorySource,
    RequestCancelledError,
    ServerConnection,
    SessionEventBatch,
    SessionEventGap,
    SessionEventRecord,
    SessionEventStream,
    SessionEventStreamItem,
    SessionHooks,
    SessionObservation,
    SessionSnapshot,
    SessionWindowSelectionSnapshot,
    StartupConfigurationPhase,
    StartupConfigurationSnapshot,
    StockConnectionCompatibility,
    TmuxError,
    WindowLayoutPreset,
    WindowLayoutSnapshot,
    WindowLinkSnapshot,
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
    client.bind_key("typed", "a", "set-buffer typed")
    client.bind_key("typed", "b", "set-buffer typed", note="description")
    key_tables: KeyTablesSnapshot = client.key_tables()
    key_table: KeyTableSnapshot = key_tables.tables[0]
    key_binding: KeyBindingSnapshot = key_table.bindings[0]
    key_note: str | None = key_binding.note
    key_arguments: list[bytes] = key_binding.commands[0].arguments
    key_removed: bool = client.unbind_key("typed", "a")
    key_table_removed: bool = client.remove_key_table("typed")
    client.select_client_key_table(1, "root")
    del key_note, key_arguments, key_removed, key_table_removed
    hook_owner: HookOwner = SessionHooks(1)
    client.set_hook(hook_owner, "session-renamed", None)
    hook_index: int = client.append_hook(hook_owner, "session-renamed", "")
    client.set_hook_member(hook_owner, "session-renamed", hook_index, "")
    hook_removed: bool = client.remove_hook_member(hook_owner, "session-renamed", hook_index)
    hook_unset: bool = client.unset_hook(hook_owner, "session-renamed")
    hooks: HookTableSnapshot = client.hooks(GlobalSessionHooks())
    scope: HookScope = hooks.hooks[0].scope
    hook_members = hooks.hooks[0].members
    if hook_members:
        arguments: list[bytes] = hook_members[0].commands[0].arguments
        del arguments
    del hook_removed, hook_unset, scope
    diagnostics: HookDiagnosticsSnapshot = client.hook_diagnostics()
    subject: HookSubjectSnapshot = diagnostics.records[0].subject
    failure: TmuxError = diagnostics.records[0].error
    discarded: int = diagnostics.discarded
    if isinstance(subject, CommandHookSnapshot):
        flag_values: list[bytes] = subject.flags[0].values
        flag_count: int = subject.flags[0].count
        positional: list[bytes] = subject.arguments
        del flag_values, flag_count, positional
    del failure, discarded
    startup: StartupConfigurationSnapshot = client.startup_configuration()
    startup_phase: StartupConfigurationPhase = startup.phase
    startup_causes: list[str] = startup.causes
    startup_truncated: bool = startup.causes_truncated
    del startup_phase, startup_causes, startup_truncated
    created: SessionSnapshot = client.create_session("typed", "/bin/sh")
    client.signal_wait_channel("typed-signal")
    client.wait_for_signal("typed-signal")
    client.lock_wait_channel("typed-lock", timeout_ms=750)
    client.unlock_wait_channel("typed-lock")
    pane: int = created.pane
    client.send_pane_input(pane, b"printf ok\\n\n")
    output: bytes = client.read_pane_output(pane)
    assert output is not None
    sessions: list[SessionSnapshot] = client.sessions()
    window_selection: SessionWindowSelectionSnapshot = client.session_window_selection(created.id)
    selected_owner: str = window_selection.server_instance
    selected_session: int = window_selection.session
    current_link: int = window_selection.current_link
    previous_link: int | None = window_selection.previous_link
    selection_revision: int = window_selection.revision
    assert selected_owner and selected_session == created.id and current_link == created.link
    assert previous_link is None or previous_link > 0
    assert selection_revision >= 0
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
    layout: WindowLayoutSnapshot = client.window_layout(created.window)
    layout_owner: str = layout.server_instance
    layout_window: int = layout.window
    saved_layout: str = layout.layout
    visible_layout: str = layout.visible_layout
    layout_revision: int = layout.revision
    status: PaneStatusSnapshot = client.pane_status(pane)
    status_owner: str = status.server_instance
    status_pane: int = status.pane
    history_size: int = status.history_size
    history_limit: int = status.history_limit
    history_bytes: int = status.history_bytes
    dead: bool = status.dead
    status_revision: int = status.revision
    assert layout_owner == status_owner and layout_window == created.window and status_pane == pane
    assert saved_layout and visible_layout and layout_revision >= 0 and status_revision >= 0
    assert history_size <= history_limit and history_bytes >= 0 and not dead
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
        source: CopyModeSource = copy_mode.source
        source_revision: int = source.revision
        source_complete: bool = source.complete
        if isinstance(source, ProgramHistorySource):
            program: ProgramHistorySource = source
            history_lines: int = program.history_lines
            alternate: bool = program.alternate_screen
            history_gap: bool = program.history_gap
            assert (
                history_lines >= 0 and isinstance(alternate, bool) and isinstance(history_gap, bool)
            )
        else:
            command: CommandOutputSource = source
            discarded: bool = command.prefix_discarded
            assert isinstance(discarded, bool)
        assert source_revision >= 0 and isinstance(source_complete, bool)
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


async def async_consumer(client: AsyncServerConnection) -> SessionSnapshot:
    """
    Check awaited snapshots and mutations against the complete compiled native operation contract.
    """
    await client.bind_key("typed", "a", "set-buffer typed", note=None)
    key_tables: KeyTablesSnapshot = await client.key_tables()
    key_note: str | None = key_tables.tables[0].bindings[0].note
    key_removed: bool = await client.unbind_key("typed", "a")
    table_removed: bool = await client.remove_key_table("typed")
    await client.select_client_key_table(1, "root")
    del key_note, key_removed, table_removed
    startup: StartupConfigurationSnapshot = await client.startup_configuration()
    startup_phase: StartupConfigurationPhase = startup.phase
    del startup_phase
    created: SessionSnapshot = await client.create_session("typed", "/bin/sh")
    await client.signal_wait_channel("typed-signal")
    await client.wait_for_signal("typed-signal")
    await client.lock_wait_channel("typed-lock", timeout_ms=750)
    await client.unlock_wait_channel("typed-lock")
    pane: int = created.pane
    await client.send_pane_input(pane, b"printf ok\\n\n")
    output: bytes = await client.read_pane_output(pane)
    assert output is not None
    sessions: list[SessionSnapshot] = await client.sessions()
    window_selection: SessionWindowSelectionSnapshot = await client.session_window_selection(
        created.id
    )
    current_link: int = window_selection.current_link
    previous_link: int | None = window_selection.previous_link
    assert current_link == created.link and (previous_link is None or previous_link > 0)
    stream: AsyncSessionEventStream = await client.subscribe_sessions()
    baseline: SessionObservation = stream.initial
    event: SessionEventRecord | SessionEventGap | None = await stream.next()
    compatibility: StockConnectionCompatibility = await client.stock_client_compatibility(1)
    await client.rename_session(created.id, "next")
    renamed_window: WindowSnapshot = await client.rename_window(created.window, "typed-window")
    assert renamed_window.name
    arranged: WindowSnapshot = await client.select_layout(created.window, WindowLayoutPreset.TILED)
    assert arranged.pane == pane
    zoom: WindowZoomSnapshot = await client.toggle_pane_zoom(pane)
    observed_zoom: WindowZoomSnapshot = await client.window_zoom(created.window)
    layout: WindowLayoutSnapshot = await client.window_layout(created.window)
    saved_layout: str = layout.layout
    visible_layout: str = layout.visible_layout
    status: PaneStatusSnapshot = await client.pane_status(pane)
    history_bytes: int = status.history_bytes
    dead: bool = status.dead
    assert saved_layout and visible_layout and history_bytes >= 0 and not dead
    zoom_owner: str = observed_zoom.server_instance
    zoom_window: int = observed_zoom.window
    zoom_pane: int | None = observed_zoom.pane
    zoom_revision: int = observed_zoom.revision
    await client.select_pane(pane, preserve_zoom=True)
    await client.select_pane(pane, False)
    await client.split_pane(pane, PaneSplitOrientation.LEFT_RIGHT, zoom_new_pane=True)
    assert zoom.window == zoom_window and zoom_owner and (zoom_revision > 0)
    assert zoom_pane is None or zoom_pane > 0
    next_layout: WindowSnapshot = await client.next_layout(created.window)
    previous_layout: WindowSnapshot = await client.previous_layout(created.window)
    assert next_layout.id == previous_layout.id == created.window
    await client.set_window_option(None, "mode-keys", "vi")
    await client.set_window_option(created.window, "mode-keys", "emacs")
    window_options: WindowOptionsSnapshot = await client.window_options(created.window)
    mode_keys: WindowModeKeys = window_options.mode_keys
    window_id: int | None = window_options.window
    assert mode_keys == WindowModeKeys.EMACS and window_id == created.window
    assert (await client.window_options(None)).server_instance
    await client.enter_copy_mode(pane)
    await client.move_copy_cursor(pane, CopyCursorDirection.RIGHT, 2)
    await client.move_copy_cursor_to(pane, CopyCursorDestination.LINE_START)
    await client.scroll_copy_mode(pane, CopyScrollMotion.PAGE_UP)
    await client.begin_copy_selection(pane)
    copy_snapshot: CopyModeSnapshot = await client.copy_mode(pane)
    copy_mode: CopyModeStateSnapshot | None = copy_snapshot.mode
    if copy_mode is not None:
        cursor: CopyPosition = copy_mode.cursor
        selection: CopySelectionSnapshot | None = copy_mode.selection
        display_revision: int = copy_snapshot.display_revision
        source: CopyModeSource = copy_mode.source
        source_revision: int = source.revision
        source_complete: bool = source.complete
        if isinstance(source, ProgramHistorySource):
            program: ProgramHistorySource = source
            history_lines: int = program.history_lines
            alternate: bool = program.alternate_screen
            history_gap: bool = program.history_gap
            assert (
                history_lines >= 0 and isinstance(alternate, bool) and isinstance(history_gap, bool)
            )
        else:
            command: CommandOutputSource = source
            discarded: bool = command.prefix_discarded
            assert isinstance(discarded, bool)
        assert source_revision >= 0 and isinstance(source_complete, bool)
        assert cursor.column >= 0 and display_revision > 0
        if selection is not None:
            anchor: CopyPosition = selection.anchor
            assert anchor.row >= 0
    copied: PasteBufferSnapshot | None = await client.copy_selection(
        pane, CopySelectionDisposition.KEEP_SELECTION
    )
    await client.clear_copy_selection(pane)
    await client.copy_selection(pane)
    await client.cancel_copy_mode(pane)
    assert copied is None or copied.automatic
    next_window: SessionSnapshot = await client.next_window(created.id)
    previous_window: SessionSnapshot = await client.previous_window(created.id)
    assert next_window.id == previous_window.id
    resized: PaneSnapshot = await client.resize_pane(pane, PaneResizeDirection.RIGHT)
    absolute: PaneSnapshot = await client.resize_pane_to(pane, columns=30, rows=8)
    await client.resize_pane_to(pane, None, 8)
    await client.resize_pane_to(pane, columns=30, rows=None)
    assert absolute.id == pane
    assert resized.id == pane
    automatic: PasteBufferSnapshot | None = await client.add_paste_buffer(b"typed bytes")
    buffers: list[PasteBufferSnapshot] = await client.paste_buffers()
    await client.paste_top_buffer(pane)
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
    await stream.aclose()
    observation: SessionObservation = await client.observe_sessions()
    changes: SessionEventBatch = await client.read_session_events(observation.next_event)
    await client.wait_session_events(observation.next_event, 1)
    await client.wait_pane_output(pane, b"typed", 1)
    links: list[WindowLinkSnapshot] = await client.window_links(created.id)
    linked: WindowLinkSnapshot = await client.link_window(created.window, created.id, 1)
    window: WindowSnapshot = await client.window(created.window)
    added: WindowLinkSnapshot = await client.create_window(created.id, 2, "typed-window")
    selected: SessionSnapshot = await client.select_window(added.id)
    text: PaneTextSnapshot = await client.read_pane_text(pane)
    clients: list[ClientSnapshot] = await client.clients()
    await client.attach_client(1, created.id)
    await client.detach_client(1)
    await client.resize_client(1)
    panes: list[PaneSnapshot] = await client.panes(created.window)
    await client.set_paste_buffer("typed", b"bytes")
    stored: bytes = await client.read_paste_buffer("typed")
    await client.paste_buffer_into_pane("typed", pane)
    await client.delete_paste_buffer("typed")
    await client.unlink_window(linked.id)
    await client.kill_session(created.id)
    assert changes.records is not None and links and window.id and selected.id
    assert text.pane == pane and clients is not None and panes and stored
    return sessions[0]


async def async_error_context(client: AsyncServerConnection) -> None:
    """Keep finalized cancellation effects and optional native error effects precisely typed."""
    try:
        await client.observe_sessions()
    except RequestCancelledError as error:
        operation: str = error.operation
        owner: str = error.server_instance
        effects: NativeRequestEffects = error.effects
        assert operation and owner is not None and effects is not None
    except TmuxError as error:
        measured: NativeRequestEffects | None = error.effects
        assert measured is None or measured == NativeRequestEffects.NONE
