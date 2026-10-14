"""Verify shared-window zoom ownership through real stock commands and terminals."""

import os
import subprocess
from functools import partial
from pathlib import Path

import pytest
import tmux_cxx

from tests.compat.test_copy_mode_clients import attached_copy_terminal
from tests.compat.test_stock_clients import discard_terminal_output, read_terminal_until
from tests.conftest import run_stock_command, stock_fixture_environment


# Independent reference processes and the lifecycle matrix belong in the outer loop.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_stock_zoom_preserves_hidden_membership_and_layout(server: str, fixture: str) -> None:
    """Stock zoom and layout changes preserve shared-window pane membership."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    reference_socket = Path(server).with_name("zoom-reference")
    assert not reference_socket.exists()
    reference = [binary, "-f", "/dev/null", "-S", str(reference_socket)]
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]
    program = "stty -echo; printf 'zoom-ready\\n'; exec /bin/cat"

    run = partial(run_stock_command, environment=environment)

    def reference_panes() -> list[list[int]]:
        """Read every reference pane's geometry and selection, including hidden membership."""
        output = run(
            reference,
            "list-panes",
            "-t",
            "zoom:0",
            "-F",
            "#{pane_id} #{pane_top} #{pane_left} #{pane_height} #{pane_width} #{pane_active}",
        )
        return [
            [int(value.removeprefix("%")) for value in row.split()]
            for row in output.decode().splitlines()
        ]

    def reference_links() -> list[tuple[int, int]]:
        """Read the second session's indexed window identities from the owned stock server."""
        output = run(
            reference,
            "list-windows",
            "-t",
            "zoom-other",
            "-F",
            "#{window_index} #{window_id}",
        )
        return [
            (int(index), int(window.removeprefix("@")))
            for index, window in (row.split() for row in output.decode().splitlines())
        ]

    try:
        run(reference, "new-session", "-d", "-s", "zoom", "-x", "80", "-y", "24", program)
        run(reference, "set-option", "-g", "status", "off")
        run(reference, "resize-window", "-t", "zoom:0", "-x", "80", "-y", "24")
        run(reference, "new-session", "-d", "-s", "zoom-other", "/bin/cat")
        run(reference, "link-window", "-s", "zoom:0", "-t", "zoom-other:3")
        with tmux_cxx.ServerConnection(server) as observer:
            session = observer.create_session("zoom", program)
            other = observer.create_session("zoom-other", "/bin/cat")
            shared = observer.link_window(session.window, other.id, 3)
            links_before = [
                (link.id, link.session, link.window, link.index, link.revision)
                for link in observer.window_links(other.id)
            ]
            reference_links_before = reference_links()
            reference_shared = next(
                window for index, window in reference_links_before if index == 3
            )
            observer.wait_pane_output(session.pane, b"zoom-ready", 500)
            for index, orientation in ((0, "-h"), (1, "-v")):
                pane = observer.panes(session.window)[index]
                run(candidate, "split-window", orientation, "-t", f"%{pane.id}", program)
                run(
                    reference,
                    "split-window",
                    orientation,
                    "-t",
                    f"%{reference_panes()[index][0]}",
                    program,
                )
            identities = [pane.id for pane in observer.panes(session.window)]
            reference_ids = [row[0] for row in reference_panes()]

            def compare(*, zoomed: bool) -> None:
                """Compare geometry, pane membership, zoom, and retained window links."""
                panes = observer.panes(session.window)
                assert [pane.id for pane in panes] == identities
                assert [[p.top, p.left, p.rows, p.columns, int(p.active)] for p in panes] == [
                    row[1:] for row in reference_panes()
                ]
                state = observer.window_zoom(session.window)
                assert state.window == session.window and len(state.server_instance) == 32
                assert (state.pane is not None) == zoomed
                if state.pane is not None:
                    assert state.pane == observer.window(session.window).pane
                links = observer.window_links(other.id)
                assert [
                    (link.id, link.session, link.window, link.index, link.revision)
                    for link in links
                ] == links_before
                assert links[1].id == shared.id and shared.index == 3
                reference_memberships = reference_links()
                assert reference_memberships == reference_links_before
                assert [(link.index, link.window == session.window) for link in links] == [
                    (index, window == reference_shared) for index, window in reference_memberships
                ]

            for endpoint, pane in ((candidate, identities[0]), (reference, reference_ids[0])):
                run(endpoint, "select-pane", "-t", f"%{pane}")
            baseline = [
                (p.id, p.top, p.left, p.rows, p.columns) for p in observer.panes(session.window)
            ]
            for endpoint, pane in ((candidate, identities[1]), (reference, reference_ids[1])):
                run(endpoint, "resize-pane", "-Z", "-t", f"%{pane}")
            compare(zoomed=True)
            observer.send_pane_input(identities[0], b"hidden-pane-runs\n")
            assert b"hidden-pane-runs\r\n" in observer.wait_pane_output(
                identities[0], b"hidden-pane-runs\r\n", 500
            )
            for endpoint, pane in ((candidate, identities[1]), (reference, reference_ids[1])):
                run(endpoint, "select-pane", "-t", f"%{pane}")
            compare(zoomed=True)
            for endpoint, pane in ((candidate, identities[0]), (reference, reference_ids[0])):
                run(endpoint, "resizep", "-Z", "-t", f"%{pane}")
            compare(zoomed=False)
            assert observer.window(session.window).pane == identities[1]
            assert [
                (p.id, p.top, p.left, p.rows, p.columns) for p in observer.panes(session.window)
            ] == baseline
            for endpoint, pane in ((candidate, identities[1]), (reference, reference_ids[1])):
                run(endpoint, "resizep", "-t", f"%{pane}", "-Z")
            for endpoint, pane in ((candidate, identities[2]), (reference, reference_ids[2])):
                run(endpoint, "selectp", "-Z", "-t", f"%{pane}")
            compare(zoomed=True)
            frozen = observer.window_zoom(session.window)
            for arguments in (
                ("resize-pane", "-Z", "-R", "-t", f"%{identities[2]}"),
                ("resize-pane", "-x", "20", "-y", "0", "-t", f"%{identities[2]}"),
                ("select-pane", "-Z", "-Z", "-t", f"%{identities[0]}"),
            ):
                rejected = subprocess.run(
                    [*candidate, *arguments], env=environment, capture_output=True, timeout=0.9
                )
                assert rejected.returncode != 0 and rejected.stderr
                assert observer.window_zoom(session.window).pane == frozen.pane
                assert observer.window_zoom(session.window).revision == frozen.revision
            for endpoint, pane in ((candidate, identities[0]), (reference, reference_ids[0])):
                run(endpoint, "select-pane", "-t", f"%{pane}")
            compare(zoomed=False)
            for endpoint, pane in ((candidate, identities[2]), (reference, reference_ids[2])):
                run(endpoint, "resize-pane", "-Z", "-t", f"%{pane}")
                run(endpoint, "resize-pane", "-x", "30", "-t", f"%{pane}")
            compare(zoomed=False)
            for endpoint, pane in ((candidate, identities[0]), (reference, reference_ids[0])):
                run(endpoint, "split-window", "-Z", "-h", "-t", f"%{pane}", program)
            identities = [pane.id for pane in observer.panes(session.window)]
            reference_ids = [row[0] for row in reference_panes()]
            compare(zoomed=True)
            for endpoint in (candidate, reference):
                run(endpoint, "select-layout", "-t", "zoom:0", "main-horizontal")
            compare(zoomed=False)
    finally:
        if reference_socket.exists():
            subprocess.run(
                [*reference, "kill-server"], env=environment, capture_output=True, timeout=0.9
            )
        reference_socket.unlink(missing_ok=True)


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_prefix_zoom_renders_only_the_selected_pane_and_routes_suffix(
    server: str, fixture: str
) -> None:
    """Prefix-z redraws the selected pane before routing retained input."""
    with tmux_cxx.ServerConnection(server) as observer:
        session = observer.create_session(
            "attached-copy", "stty -echo; printf 'zoom-main\\n'; exec /bin/cat"
        )
        hidden = observer.split_pane(
            session.pane,
            tmux_cxx.PaneSplitOrientation.LEFT_RIGHT,
            "printf 'zoom-hidden\\n'; exec /bin/cat",
        )
        observer.select_pane(session.pane)
        observer.wait_pane_output(session.pane, b"zoom-main", 500)
        observer.wait_pane_output(hidden.id, b"zoom-hidden", 500)
        with attached_copy_terminal(server, fixture) as (master, _, client):
            read_terminal_until(master, b"zoom-main")
            discard_terminal_output(master)
            os.write(master, b"\x02zzoom-input\n")
            observer.wait_pane_output(session.pane, b"zoom-input\r\n", 500)
            rendered = read_terminal_until(master, b"zoom-input")
            # Earlier queued redraws may precede the frame containing post-zoom input.
            zoom_frame = rendered.rsplit(b"\x1b[H\x1b[2J", 1)[-1]
            assert b"zoom-input" in zoom_frame and b"zoom-hidden" not in zoom_frame
            assert observer.window_zoom(session.window).pane == session.pane
            panes = observer.panes(session.window)
            assert len(panes) == 2 and (panes[0].rows, panes[0].columns) == (6, 24)
            assert (panes[1].rows, panes[1].columns) == (6, 11)
            compatibility = observer.stock_client_compatibility(observer.clients()[0].id)
            assert "layout_requests_validate_before_effects" in compatibility.quirks
            discard_terminal_output(master)
            os.write(master, b"\x02zrestored-input\n")
            observer.wait_pane_output(session.pane, b"restored-input\r\n", 500)
            read_terminal_until(master, b"zoom-hidden")
            assert observer.window_zoom(session.window).pane is None
            os.write(master, b"\x02d")
            read_terminal_until(master, b"\x1b[?1049l")
            assert client.wait(timeout=0.7) == 0, (
                client.stderr.read() if client.stderr is not None else b""
            )
