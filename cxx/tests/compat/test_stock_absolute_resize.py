"""Compare absolute pane geometry and live PTY dimensions with owned stock servers."""

import os
import subprocess
from pathlib import Path

import pytest
import tmux_cxx

from tests.conftest import stock_fixture_environment


# Independent reference servers and repeated real-client commands belong in the outer loop.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_absolute_pane_sizes_follow_stock_ancestors(server: str, fixture: str) -> None:
    """Both stock releases match nested pane sizes, selection, and live program dimensions."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    reference_socket = Path(server).with_name("absolute-reference")
    assert not reference_socket.exists()
    reference = [binary, "-f", "/dev/null", "-S", str(reference_socket)]
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]
    program = (
        "stty -echo; printf 'size-ready\\n'; "
        "while IFS= read -r token; do printf '%s ' \"$token\"; stty size; done"
    )

    def run(endpoint: list[str], *arguments: str) -> bytes:
        """Run one bounded command against this test's owned candidate or reference endpoint."""
        result = subprocess.run(
            [*endpoint, *arguments], env=environment, capture_output=True, timeout=0.9
        )
        assert result.returncode == 0, result.stderr
        return result.stdout

    def reference_panes() -> list[list[int]]:
        """Read reference pane identities, geometry, and selection in logical order."""
        output = run(
            reference,
            "list-panes",
            "-t",
            "absolute:0",
            "-F",
            "#{pane_id} #{pane_top} #{pane_left} #{pane_height} #{pane_width} #{pane_active}",
        )
        return [
            [int(value.removeprefix("%")) for value in row.split()]
            for row in output.decode().splitlines()
        ]

    try:
        run(reference, "new-session", "-d", "-s", "absolute", "-x", "80", "-y", "24", program)
        run(reference, "set-option", "-g", "status", "off")
        run(reference, "resize-window", "-t", "absolute:0", "-x", "80", "-y", "24")
        with tmux_cxx.ServerConnection(server) as observer:
            session = observer.create_session("absolute", program)
            observer.wait_pane_output(session.pane, b"size-ready", 500)
            for index, orientation in ((0, "-h"), (0, "-v"), (2, "-v")):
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
            active = observer.window(session.window).pane
            for ordinal, (index, dimensions) in enumerate(
                (
                    (0, ("-x", "32")),
                    (1, ("-y", "8")),
                    (2, ("-x", "55")),
                    (3, ("-x", "2147483647", "-y", "2147483647")),
                    (0, ("-x", "1", "-y", "1")),
                    (1, ("-x", "40", "-y", "6")),
                )
            ):
                pane = observer.panes(session.window)[index]
                reference_id = reference_panes()[index][0]
                name = "resize-pane" if ordinal % 2 else "resizep"
                run(candidate, name, "-t", f"%{pane.id}", *dimensions)
                run(reference, name, "-t", f"%{reference_id}", *dimensions)
                panes = observer.panes(session.window)
                assert [pane.id for pane in panes] == identities
                assert observer.window(session.window).pane == active
                assert (
                    observer.window(session.window).rows,
                    observer.window(session.window).columns,
                ) == (24, 80)
                assert [[p.top, p.left, p.rows, p.columns, int(p.active)] for p in panes] == [
                    row[1:] for row in reference_panes()
                ]
            pane = observer.panes(session.window)[1]
            token = b"absolute-accepted"
            observer.send_pane_input(pane.id, token + b"\n")
            expected = token + f" {pane.rows} {pane.columns}\r\n".encode()
            assert expected in observer.wait_pane_output(pane.id, expected, 500)

            observer.enter_copy_mode(pane.id)
            observer.begin_copy_selection(pane.id)
            before = observer.window(session.window)
            frozen = observer.copy_mode(pane.id)
            assert frozen.mode is not None and frozen.mode.selection is not None
            for dimensions in (
                ("-x", "20", "-y", "0"),
                ("-x", "0"),
                ("-y", "2147483648"),
                ("-x", "50%"),
                ("-x", "20", "-x", "30"),
                ("-y", "8", "-L"),
                ("-x", "20", "extra"),
            ):
                rejected = subprocess.run(
                    [*candidate, "resize-pane", "-t", f"%{pane.id}", *dimensions],
                    env=environment,
                    capture_output=True,
                    timeout=0.9,
                )
                assert rejected.returncode != 0 and rejected.stderr
                assert observer.window(session.window).revision == before.revision
                preserved = observer.copy_mode(pane.id)
                assert preserved.mode is not None and preserved.mode.selection is not None
                assert preserved.display_revision == frozen.display_revision
                assert preserved.mode.lines == frozen.mode.lines
    finally:
        if reference_socket.exists():
            subprocess.run(
                [*reference, "kill-server"], env=environment, capture_output=True, timeout=0.9
            )
        reference_socket.unlink(missing_ok=True)
