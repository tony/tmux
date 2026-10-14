"""Verify shared-window layout cycles through stock commands and interactive keys."""

import os
import subprocess
from pathlib import Path

import pytest
import tmux_cxx

from tests.compat.test_copy_mode_clients import attached_copy_terminal
from tests.compat.test_stock_clients import discard_terminal_output, read_terminal_until
from tests.conftest import stock_fixture_environment


# Independent reference processes and a complete preset cycle belong in the outer loop.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_stock_layout_cycle_matches_modern_shared_window(server: str, fixture: str) -> None:
    """Both stock clients cycle a linked window in modern order without replacing panes."""
    binary = os.environ[fixture]
    reference_socket = Path(server).with_name("cycle-reference")
    assert not reference_socket.exists()
    reference = [
        os.environ["TMUX_CXX_MODERN_STOCK_CLIENT"],
        "-f",
        "/dev/null",
        "-S",
        str(reference_socket),
    ]
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]

    def run(endpoint: list[str], *arguments: str) -> bytes:
        """Run one bounded command against an owned candidate or reference endpoint."""
        completed = subprocess.run(
            [*endpoint, *arguments],
            env=stock_fixture_environment(endpoint[0]),
            capture_output=True,
            timeout=0.9,
        )
        assert completed.returncode == 0, completed.stderr
        return completed.stdout

    def reference_geometry() -> list[list[int]]:
        """Read modern reference pane geometry and selection in logical order."""
        rows = run(
            reference,
            "list-panes",
            "-t",
            "cycle:0",
            "-F",
            "#{pane_top} #{pane_left} #{pane_height} #{pane_width} #{pane_active}",
        )
        return [[int(value) for value in row.split()] for row in rows.decode().splitlines()]

    try:
        run(reference, "new-session", "-d", "-s", "cycle", "-x", "80", "-y", "24", "/bin/cat")
        run(reference, "set-option", "-g", "status", "off")
        run(reference, "resize-window", "-t", "cycle:0", "-x", "80", "-y", "24")
        run(reference, "new-session", "-d", "-s", "cycle-other", "/bin/cat")
        run(reference, "link-window", "-s", "cycle:0", "-t", "cycle-other:3")
        with tmux_cxx.ServerConnection(server) as observer:
            session = observer.create_session("cycle", "/bin/cat")
            other = observer.create_session("cycle-other", "/bin/cat")
            linked = observer.link_window(session.window, other.id, 3)
            for _ in range(3):
                observer.split_pane(
                    session.pane, tmux_cxx.PaneSplitOrientation.LEFT_RIGHT, "/bin/cat"
                )
                run(reference, "split-window", "-h", "-t", "cycle:0.0", "/bin/cat")
            identities = [pane.id for pane in observer.panes(session.window)]
            actions = [
                ("next-layout", "-t", "cycle:0"),
                ("previous-layout", "-t", "cycle-other:3"),
                ("nextl", "-t", "cycle-other:3"),
                ("prevl", "-t", "cycle:0"),
                ("selectl", "-n", "-t", "cycle-other:3"),
                ("select-layout", "-t", "cycle:0", "-p"),
                *[("next-layout", "-t", "cycle:0")] * 7,
            ]
            for action in actions:
                run(candidate, *action)
                run(reference, *action)
                panes = observer.panes(session.window)
                assert [pane.id for pane in panes] == identities
                assert [
                    [p.top, p.left, p.rows, p.columns, int(p.active)] for p in panes
                ] == reference_geometry()
                assert observer.window_links(other.id)[1].id == linked.id
            before = observer.window(session.window)
            for action in (
                ("select-layout", "-n", "-p", "-t", "cycle:0"),
                ("select-layout", "-n", "-t", "cycle:0", "tiled"),
                ("next-layout", "-t", "cycle"),
                ("previous-layout", "-t", "missing:0"),
            ):
                rejected = subprocess.run(
                    [*candidate, *action],
                    env=stock_fixture_environment(binary),
                    capture_output=True,
                    timeout=0.9,
                )
                assert rejected.returncode != 0 and rejected.stderr
                assert observer.window(session.window).revision == before.revision
    finally:
        if reference_socket.exists():
            subprocess.run(
                [*reference, "kill-server"],
                env=stock_fixture_environment(reference[0]),
                capture_output=True,
                timeout=0.9,
            )
        reference_socket.unlink(missing_ok=True)


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_prefix_space_resolves_input_after_layout_resize(server: str, fixture: str) -> None:
    """Cycling resizes the program before retained keys cancel copy mode and deliver input."""
    program = (
        "stty -echo; printf 'layout-ready\\n'; "
        "while IFS= read -r token; do printf '%s ' \"$token\"; stty size; done"
    )
    with tmux_cxx.ServerConnection(server) as observer:
        session = observer.create_session("attached-copy", program)
        observer.wait_pane_output(session.pane, b"layout-ready", 500)
        observer.split_pane(session.pane, tmux_cxx.PaneSplitOrientation.LEFT_RIGHT, "/bin/cat")
        observer.select_pane(session.pane)
        with attached_copy_terminal(server, fixture) as (master, _, client):
            read_terminal_until(master, b"layout-ready")
            observer.select_layout(session.window, tmux_cxx.WindowLayoutPreset.EVEN_VERTICAL)
            observer.enter_copy_mode(session.pane)
            frozen = observer.copy_mode(session.pane)
            assert frozen.mode is not None
            discard_terminal_output(master)
            os.write(master, b"\x02 qlayout-cycled\n")
            observer.wait_pane_output(session.pane, b"layout-cycled 4 24\r\n", 500)
            assert observer.copy_mode(session.pane).mode is None
            pane = observer.panes(session.window)[0]
            assert pane.id == session.pane and (pane.rows, pane.columns) == (4, 24)
            read_terminal_until(master, b"layout-cycled 4 24")
            compatibility = observer.stock_client_compatibility(observer.clients()[0].id)
            assert {"next-layout", "nextl", "previous-layout", "prevl"} <= set(
                compatibility.commands
            )
            os.write(master, b"\x02d")
            read_terminal_until(master, b"\x1b[?1049l")
            assert client.wait(timeout=0.7) == 0


# The legacy ordering witness starts an independent upstream server.
@pytest.mark.slow
def test_tmux_34_cycle_order_is_a_declared_difference(server: str) -> None:
    """The legacy cycle skips mirrored presets while the C++ window follows the modern catalog."""
    binary = os.environ["TMUX_CXX_STOCK_CLIENT"]
    environment = stock_fixture_environment(binary)
    reference_socket = Path(server).with_name("legacy-cycle")
    reference = [binary, "-f", "/dev/null", "-S", str(reference_socket)]
    assert not reference_socket.exists()

    def run(*arguments: str) -> bytes:
        """Run one bounded command against the owned legacy reference server."""
        result = subprocess.run(
            [*reference, *arguments], env=environment, capture_output=True, timeout=0.9
        )
        assert result.returncode == 0, result.stderr
        return result.stdout

    try:
        run("new-session", "-d", "-s", "cycle", "-x", "80", "-y", "24", "/bin/cat")
        run("set-option", "-g", "status", "off")
        run("resize-window", "-t", "cycle:0", "-x", "80", "-y", "24")
        with tmux_cxx.ServerConnection(server) as observer:
            session = observer.create_session("cycle", "/bin/cat")
            for _ in range(2):
                observer.split_pane(
                    session.pane, tmux_cxx.PaneSplitOrientation.LEFT_RIGHT, "/bin/cat"
                )
                run("split-window", "-d", "-h", "-t", "cycle:0.0", "/bin/cat")
            run("select-layout", "-t", "cycle:0", "main-horizontal")
            run("next-layout", "-t", "cycle:0")
            legacy = run("display-message", "-p", "-t", "cycle:0.0", "#{pane_top} #{pane_left}")
            assert legacy.strip() == b"0 0"
            observer.select_layout(session.window, tmux_cxx.WindowLayoutPreset.MAIN_HORIZONTAL)
            observer.next_layout(session.window)
            pane = observer.panes(session.window)[0]
            assert pane.id == session.pane and pane.top > 0 and pane.left == 0
    finally:
        if reference_socket.exists():
            subprocess.run(
                [*reference, "kill-server"], env=environment, capture_output=True, timeout=0.9
            )
        reference_socket.unlink(missing_ok=True)
