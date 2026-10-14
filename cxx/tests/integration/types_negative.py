from tmux_cxx import AsyncServerConnection, PaneSplitOrientation, ServerConnection


def consumer(client: ServerConnection) -> None:
    """Require argument, return-assignment, and missing-export diagnostics."""
    client.rename_session("not-an-id", "next")
    client.select_layout(1, "even-horizontal")
    client.toggle_pane_zoom("not-a-pane")
    client.window_zoom("not-a-window")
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


async def async_consumer(client: AsyncServerConnection) -> None:
    """
    Reject invalid awaited identities, option flags, and result assignments without widening the
    async facade.
    """
    await client.rename_session("not-an-id", "next")
    await client.select_layout(1, "even-horizontal")
    await client.toggle_pane_zoom("not-a-pane")
    await client.select_pane(1, "preserve")
    await client.resize_pane_to(1, "wide", 8)
    wrong: str = await client.sessions()
    wrong_zoom: str = await client.window_zoom(1)
    client.absent_export()
    print(wrong, wrong_zoom)
