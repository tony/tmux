"""Exercise the installed Python extension without build-tree import fallbacks."""

import asyncio
import sys
from pathlib import Path

import tmux_cxx
import tmux_cxx._native as native


def installed_provenance(prefix: Path) -> None:
    """Require both the Python facade and native extension beneath this consumer's install."""
    assert Path(sys.prefix).resolve() == prefix.resolve(), "unexpected Python consumer environment"
    assert tmux_cxx.__file__ is not None
    assert native.__file__ is not None
    for module in (tmux_cxx, native):
        assert module.__file__ is not None
        assert Path(module.__file__).resolve().is_relative_to(prefix.resolve()), (
            "Python imported outside the installed consumer"
        )


def create_session(socket: str, record: Path) -> None:
    """Create three persistent shells, arrange their shared window, and close local admission."""
    with tmux_cxx.ServerConnection(socket) as connection:
        defaults = connection.window_options(None)
        assert defaults.window is None and defaults.mode_keys == tmux_cxx.WindowModeKeys.EMACS
        assert defaults.revision == 0
        connection.set_window_option(None, "mode-keys", "vi")
        session = connection.create_session("installed", "/bin/sh")
        inherited = connection.window_options(session.window)
        assert inherited.mode_keys == tmux_cxx.WindowModeKeys.VI
        assert (
            inherited.window == session.window
            and inherited.server_instance == defaults.server_instance
        )
        connection.set_window_option(session.window, "mode-keys", "emacs")
        connection.set_hook(
            tmux_cxx.SessionHooks(session.id),
            "session-renamed",
            "kill-session -t missing-installed-hook-target",
        )
        connection.set_hook_member(
            tmux_cxx.SessionHooks(session.id),
            "session-renamed",
            7,
            "wait-for -S installed-python-hook-done",
        )
        connection.rename_session(session.id, "installed-python")
        connection.wait_for_signal("installed-python-hook-done", 500)
        diagnostics = connection.hook_diagnostics()
        assert diagnostics.server_instance == inherited.server_instance
        assert diagnostics.discarded == 0 and len(diagnostics.records) == 1
        failure = diagnostics.records[0]
        assert isinstance(failure.subject, tmux_cxx.SessionHookSubject)
        assert failure.subject.id == session.id and failure.subject.name == "installed-python"
        assert failure.error.code == "not_found"
        connection.bind_key("installed-keys", "a", "setb -b key-result 'installed bytes'", "python")
        key_tables = connection.key_tables()
        assert key_tables.server_instance == inherited.server_instance
        key_table = next(table for table in key_tables.tables if table.name == "installed-keys")
        assert key_table.bindings[0].commands[0].arguments[-1] == b"installed bytes"
        second = connection.split_pane(session.pane, tmux_cxx.PaneSplitOrientation.LEFT_RIGHT)
        third = connection.split_pane(
            second.id, tmux_cxx.PaneSplitOrientation.TOP_BOTTOM, zoom_new_pane=True
        )
        split_zoom = connection.window_zoom(session.window)
        assert (
            split_zoom.pane == third.id and split_zoom.server_instance == inherited.server_instance
        )
        assert (third.rows, third.columns) == (24, 80)
        connection.select_pane(session.pane)
        assert connection.window_zoom(session.window).pane is None
        resized = connection.resize_pane_to(second.id, 30, 8)
        assert resized.window == session.window and not resized.active
        assert (resized.columns, resized.rows) == (30, 8)
        advanced = connection.next_layout(session.window)
        restored = connection.previous_layout(session.window)
        assert advanced.id == restored.id == session.window
        assert advanced.pane == restored.pane == session.pane
        assert restored.revision > advanced.revision
        arranged = connection.select_layout(
            session.window, tmux_cxx.WindowLayoutPreset.MAIN_VERTICAL_MIRRORED
        )
        assert arranged.pane == session.pane
        panes = connection.panes(session.window)
        assert [pane.id for pane in panes] == [session.pane, second.id, third.id]
        assert [(pane.top, pane.left, pane.rows, pane.columns) for pane in panes] == [
            (0, 2, 24, 78),
            (0, 0, 12, 1),
            (13, 0, 11, 1),
        ]
        zoomed = connection.toggle_pane_zoom(session.pane)
        assert zoomed.window == session.window and zoomed.pane == session.pane
        assert zoomed.server_instance == inherited.server_instance
        connection.select_pane(second.id, preserve_zoom=True)
        assert connection.window_zoom(session.window).pane == second.id
        connection.select_pane(session.pane, False)
        assert connection.window_zoom(session.window).pane is None
        assert [
            (pane.top, pane.left, pane.rows, pane.columns)
            for pane in connection.panes(session.window)
        ] == [(pane.top, pane.left, pane.rows, pane.columns) for pane in panes]
        owner = connection.observe_sessions().next_event.server_instance
        automatic = connection.add_paste_buffer(b"installed-python-buffer")
        assert automatic is not None and automatic.automatic
        connection.set_paste_buffer("installed-named", b"named buffers are skipped")
        assert [buffer.automatic for buffer in connection.paste_buffers()] == [False, True]
        connection.send_pane_input(
            session.pane, b"printf '\\033[2J\\033[Hinstalled-copy-seed\\n'\n"
        )
        connection.wait_pane_output(session.pane, b"\x1b[Hinstalled-copy-seed\r\n")
        connection.enter_copy_mode(session.pane)
        connection.move_copy_cursor_to(session.pane, tmux_cxx.CopyCursorDestination.HISTORY_START)
        connection.move_copy_cursor_to(session.pane, tmux_cxx.CopyCursorDestination.LINE_START)
        connection.begin_copy_selection(session.pane)
        connection.move_copy_cursor(session.pane, tmux_cxx.CopyCursorDirection.RIGHT, 2)
        copied = connection.copy_mode(session.pane)
        assert copied.server_instance == owner and copied.mode is not None
        assert copied.mode.lines[0].startswith("installed-copy-seed")
        assert copied.mode.selection is not None and copied.mode.selection.end.column == 2
        record.write_text(f"{session.id} {session.pane} {owner}\n")
    try:
        connection.sessions()
    except tmux_cxx.TmuxError as error:
        assert error.code == "closed"
    else:
        raise AssertionError("closed installed Python connection admitted a request")
    asyncio.run(exercise_async(socket, session.id, session.pane))


async def exercise_async(socket: str, session: int, pane: int) -> None:
    """
    Await installed native mutation, PTY traffic, subscription delivery, and draining disposal.
    """
    async with tmux_cxx.AsyncServerConnection(socket) as connection:
        baseline = await connection.observe_sessions()
        assert baseline.sessions[0].id == session
        selection = await connection.session_window_selection(session)
        assert selection.server_instance == baseline.next_event.server_instance
        assert selection.session == session and selection.current_link == baseline.sessions[0].link
        assert selection.previous_link is None
        layout = await connection.window_layout(baseline.sessions[0].window)
        assert layout.server_instance == baseline.next_event.server_instance
        assert layout.window == baseline.sessions[0].window and layout.layout
        assert layout.visible_layout == layout.layout
        status = await connection.pane_status(pane)
        assert status.server_instance == baseline.next_event.server_instance and status.pane == pane
        assert status.history_size <= status.history_limit and status.history_bytes >= 0
        assert not status.dead
        stream = await connection.subscribe_sessions()
        pending = asyncio.create_task(stream.next())
        await connection.rename_session(session, "installed-async")
        delivered = await pending
        assert isinstance(delivered, tmux_cxx.SessionEventRecord)
        assert isinstance(delivered.event, tmux_cxx.SessionRenamedEvent)
        assert delivered.event.name == "installed-async"
        await stream.aclose()
        await connection.rename_session(session, "installed-python")
        await connection.send_pane_input(pane, b"printf 'python-async-%s\\n' 'installed-pty'\n")
        assert b"python-async-installed-pty" in await connection.wait_pane_output(
            pane, b"python-async-installed-pty", 500
        )
        retained = await connection.copy_mode(pane)
        assert retained.mode is not None and retained.mode.selection is not None
        assert retained.mode.selection.end.column == 2
        with_error = False
        try:
            await connection.rename_session(999999, "missing")
        except tmux_cxx.TmuxError as error:
            with_error = True
            assert error.code == "not_found" and error.operation == "session.rename"
            assert error.effects == tmux_cxx.NativeRequestEffects.POSSIBLE
        assert with_error
    try:
        await connection.sessions()
    except tmux_cxx.TmuxError as error:
        assert error.code == "closed" and error.effects == tmux_cxx.NativeRequestEffects.NONE
    else:
        raise AssertionError("closed installed asynchronous connection admitted a request")


def observe_session(socket: str, record: Path) -> None:
    """Verify Node's mutation, actual shell output, and persistence after both clients exit."""
    session_text, pane_text, owner = record.read_text().split()
    session_id, pane_id = int(session_text), int(pane_text)
    with tmux_cxx.ServerConnection(socket) as observer:
        observation = observer.observe_sessions()
        key_tables = observer.key_tables()
        assert key_tables.server_instance == owner
        key_table = next(table for table in key_tables.tables if table.name == "installed-keys")
        assert key_table.bindings[0].note == "node"
        assert key_table.bindings[0].commands[0].arguments[-1] == b"installed bytes"
        assert observer.remove_key_table("installed-keys")
        assert observation.next_event.server_instance == owner
        assert len(observation.sessions) == 1
        assert observation.sessions[0].id == session_id
        assert observation.sessions[0].name == "installed-node"
        assert observation.sessions[0].pane == pane_id
        selection = observer.session_window_selection(session_id)
        assert selection.server_instance == owner and selection.session == session_id
        assert selection.current_link == observation.sessions[0].link
        assert selection.previous_link is None
        window = observation.sessions[0].window
        layout = observer.window_layout(window)
        assert layout.server_instance == owner and layout.window == window and layout.layout
        assert layout.visible_layout == layout.layout
        status = observer.pane_status(pane_id)
        assert status.server_instance == owner and status.pane == pane_id
        assert status.history_size <= status.history_limit and status.history_bytes >= 0
        assert not status.dead
        assert observer.window_options(None).mode_keys == tmux_cxx.WindowModeKeys.VI
        zoom = observer.window_zoom(window)
        assert zoom.server_instance == owner and zoom.window == window and zoom.pane is None
        options = observer.window_options(window)
        assert options.window == window and options.server_instance == owner
        assert options.mode_keys == tmux_cxx.WindowModeKeys.EMACS and options.revision > 0
        panes = observer.panes(window)
        assert len(panes) == 3
        assert panes[0].id == pane_id
        assert [pane.active for pane in panes] == [True, False, False]
        assert [(pane.top, pane.left, pane.rows, pane.columns) for pane in panes] == [
            (0, 0, 11, 39),
            (0, 40, 11, 40),
            (12, 0, 12, 80),
        ]
        output = observer.read_pane_output(pane_id)
        assert b"installed-node-current-pty" in output
        assert b"installed-node-lts-pty" in output
        assert b"installed-buffer-node-current-pty" in output
        assert b"installed-buffer-node-lts-pty" in output
        buffers = observer.paste_buffers()
        assert len(buffers) == 6
        assert buffers[0].automatic and buffers[0].revision > 0
        assert observer.read_paste_buffer(buffers[0].name).startswith(b"printf 'installed-buffer-")
        copied = observer.copy_mode(pane_id)
        assert (
            copied.server_instance == owner and copied.pane == pane_id and copied.mode is not None
        )
        assert copied.mode.mode_keys == copied.mode.highlight_keys == tmux_cxx.WindowModeKeys.EMACS
        assert copied.mode.lines[0].startswith("installed-copy-seed")
        assert copied.mode.selection is not None and copied.mode.selection.end.column == 2
        assert copied.mode.cursor.column == 2 and copied.display_revision > 0
        observer.send_pane_input(pane_id, b"printf 'python-%s\\n' 'installed-pty'\n")
        assert b"python-installed-pty" in observer.wait_pane_output(
            pane_id, b"python-installed-pty", 500
        )
        retained = observer.copy_mode(pane_id)
        assert retained.mode is not None
        assert isinstance(retained.mode.source, tmux_cxx.ProgramHistorySource)
        assert isinstance(copied.mode.source, tmux_cxx.ProgramHistorySource)
        assert retained.mode.source.revision == copied.mode.source.revision
        assert retained.mode.lines == copied.mode.lines
        assert retained.display_revision == copied.display_revision
        assert observer.read_pane_text(pane_id).revision > copied.mode.source.revision
        observer.cancel_copy_mode(pane_id)
        assert observer.copy_mode(pane_id).mode is None


def main() -> None:
    """Validate installed provenance and run the requested shared-daemon consumer phase."""
    phase, socket, prefix, record = sys.argv[1:]
    installed_provenance(Path(prefix))
    if phase == "create":
        create_session(socket, Path(record))
    elif phase == "observe":
        observe_session(socket, Path(record))
    elif phase != "probe":
        raise ValueError(f"unknown installed consumer phase: {phase}")


if __name__ == "__main__":
    main()
