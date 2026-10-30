from tmux_cxx import (
    AsyncServerConnection,
    CommandHookSnapshot,
    CopyModeSource,
    PaneSplitOrientation,
    ProgramHistorySource,
    ServerConnection,
    SessionHooks,
)


def consumer(client: ServerConnection) -> None:
    """Require argument, return-assignment, and missing-export diagnostics."""
    client.bind_key("typed", "x", b"set-buffer bytes")
    client.bind_key("typed", "x", "set-buffer text", note=1)
    client.select_client_key_table("not-a-client", "root")
    wrong_key_table: str = client.key_tables()
    wrong_key_arguments: list[str] = client.key_tables().tables[0].bindings[0].commands[0].arguments
    client.key_tables().tables[0].bindings[0].note = "reassigned"
    del wrong_key_table, wrong_key_arguments
    client.hooks(1)
    client.set_hook(SessionHooks(1), "session-renamed", b"bytes-are-not-command-text")
    client.set_hook_member(SessionHooks(1), "session-renamed", "zero", "")
    wrong_hook: str = client.hooks(SessionHooks(1))
    hook_members = client.hooks(SessionHooks(1)).hooks[0].members
    if hook_members:
        wrong_arguments: list[str] = hook_members[0].commands[0].arguments
        del wrong_arguments
    del wrong_hook
    diagnostics = client.hook_diagnostics()
    diagnostics.discarded = 0
    wrong_failure: str = diagnostics.records[0].error
    subject = diagnostics.records[0].subject
    if isinstance(subject, CommandHookSnapshot):
        wrong_flag_values: list[str] = subject.flags[0].values
        del wrong_flag_values
    del wrong_failure
    client.rename_session("not-an-id", "next")
    client.wait_for_signal(1)
    client.wait_for_signal("gate", "soon")
    client.signal_wait_channel(1)
    client.lock_wait_channel("gate", "soon")
    client.unlock_wait_channel(1)
    wrong_wait: str = client.wait_for_signal("gate")
    client.session_window_selection("not-a-session")
    wrong_selection: str = client.session_window_selection(1)
    selection = client.session_window_selection(1)
    wrong_previous_link: str = selection.previous_link
    selection.previous_link = 1
    client.select_layout(1, "even-horizontal")
    client.toggle_pane_zoom("not-a-pane")
    client.window_zoom("not-a-window")
    client.window_layout("not-a-window")
    client.pane_status("not-a-pane")
    wrong_window_layout: str = client.window_layout(1)
    wrong_pane_status: str = client.pane_status(1)
    status = client.pane_status(1)
    wrong_history_bytes: str = status.history_bytes
    wrong_dead: str = status.dead
    status.dead = False
    layout = client.window_layout(1)
    wrong_layout_text: int = layout.layout
    layout.visible_layout = "changed"
    client.select_pane(1, "preserve")
    client.split_pane(1, PaneSplitOrientation.LEFT_RIGHT, zoom_new_pane="zoom")
    wrong_zoom: str = client.toggle_pane_zoom(1)
    zoom = client.window_zoom(1)
    wrong_zoom_pane: str = zoom.pane
    zoom.pane = 1
    client.next_layout("not-a-window")
    client.previous_layout("not-a-window")
    client.resize_pane_to("not-a-pane", 30, 8)
    client.resize_pane_to(1, "wide", 8)
    client.resize_pane_to(1, 30, "tall")
    wrong_size: str = client.resize_pane_to(1, 30, 8)
    wrong_layout: str = client.next_layout(1)
    client.set_window_option("not-a-window", "mode-keys", "vi")
    client.window_options("not-a-window")
    client.enter_copy_mode("not-a-pane")
    client.move_copy_cursor(1, "right", 2)
    client.move_copy_cursor_to(1, "line_start")
    client.scroll_copy_mode(1, "page_up")
    client.copy_selection(1, "cancel_mode")
    wrong_copy: str = client.copy_mode(1)
    wrong: str = client.sessions()
    client.absent_export()
    print(wrong)
    print(wrong_copy)
    print(wrong_layout)
    print(wrong_size)
    print(wrong_zoom)
    print(wrong_zoom_pane)
    print(wrong_selection, wrong_previous_link)
    print(wrong_wait)
    print(
        wrong_window_layout, wrong_pane_status, wrong_history_bytes, wrong_dead, wrong_layout_text
    )


async def async_consumer(client: AsyncServerConnection) -> None:
    """
    Reject invalid awaited identities, option flags, and result assignments without widening the
    async facade.
    """
    await client.bind_key("typed", "x", "set-buffer text", note=1)
    await client.select_client_key_table("not-a-client", "root")
    wrong_key_table: str = await client.key_tables()
    del wrong_key_table
    await client.rename_session("not-an-id", "next")
    await client.wait_for_signal(1)
    await client.signal_wait_channel(1)
    await client.lock_wait_channel("gate", "soon")
    await client.unlock_wait_channel(1)
    wrong_wait: str = await client.wait_for_signal("gate")
    await client.session_window_selection("not-a-session")
    wrong_selection: str = await client.session_window_selection(1)
    await client.select_layout(1, "even-horizontal")
    await client.toggle_pane_zoom("not-a-pane")
    await client.window_layout("not-a-window")
    await client.pane_status("not-a-pane")
    wrong_window_layout: str = await client.window_layout(1)
    wrong_pane_status: str = await client.pane_status(1)
    await client.select_pane(1, "preserve")
    await client.resize_pane_to(1, "wide", 8)
    wrong: str = await client.sessions()
    wrong_zoom: str = await client.window_zoom(1)
    client.absent_export()
    print(wrong, wrong_zoom, wrong_window_layout, wrong_pane_status, wrong_selection, wrong_wait)


def copy_source(source: CopyModeSource) -> None:
    """Reject cross-source evidence and mutable or narrowed revision fields."""
    wrong_revision: str = source.revision
    source.revision = 1
    if isinstance(source, ProgramHistorySource):
        print(source.prefix_discarded)
    else:
        print(source.history_lines, source.alternate_screen, source.history_gap)
    print(wrong_revision)
