"""Exercise stock read commands against owned C++ and pinned upstream servers."""

import os
import shlex
import subprocess
from collections.abc import Generator
from contextlib import contextmanager
from pathlib import Path

import pytest
import tmux_cxx

from tests.conftest import run_stock_command, stock_fixture_environment


@contextmanager
def owned_read_reference(server: str, binary: str) -> Generator[list[str]]:
    """Retain one isolated stock reference endpoint and clean up only its server socket."""
    socket = Path(server).with_name("read-reference")
    assert not socket.exists()
    endpoint = [binary, "-f", "/dev/null", "-S", str(socket)]
    try:
        yield endpoint
    finally:
        if socket.exists():
            subprocess.run(
                [*endpoint, "kill-server"],
                env=stock_fixture_environment(binary),
                capture_output=True,
                timeout=0.9,
            )
        socket.unlink(missing_ok=True)


def read_rows(endpoint: list[str], *arguments: str) -> list[list[str]]:
    """Read tab-separated stock rows while preserving empty format fields."""
    output = run_stock_command(
        endpoint, *arguments, environment=stock_fixture_environment(endpoint[0])
    )
    return [line.split("\t") for line in output.decode().splitlines()]


def read_metadata(observer: tmux_cxx.ServerConnection) -> list[tuple[str, int, int, int]]:
    """Snapshot entity revisions and selections before stock reads."""
    result: list[tuple[str, int, int, int]] = []
    windows: set[int] = set()
    for session in observer.sessions():
        result.append(("session", session.id, session.revision, session.link))
        for link in observer.window_links(session.id):
            result.append(("link", link.id, link.revision, link.index))
            if link.window in windows:
                continue
            windows.add(link.window)
            window = observer.window(link.window)
            result.append(("window", window.id, window.revision, window.pane))
            result.extend(
                ("pane", pane.id, pane.revision, int(pane.active))
                for pane in observer.panes(window.id)
            )
    return result


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_stock_reads_keep_link_context_and_logical_pane_order(server: str, fixture: str) -> None:
    """Keep linked context and logical pane order through layout and zoom."""
    binary = os.environ[fixture]
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]
    window_format = (
        "#{session_name}\t#{window_index}\t#{window_name}\t#{window_id}\t"
        "#{window_active}\t#{window_width}\t#{window_height}\t#{window_panes}\t#{line}"
    )
    pane_format = (
        "#{session_name}\t#{window_index}\t#{window_id}\t#{pane_index}\t#{pane_id}\t"
        "#{window_active}\t#{pane_active}\t#{pane_top}\t#{pane_left}\t"
        "#{pane_height}\t#{pane_width}\t#{line}"
    )
    shared_name = "shared λ #{pane_id}"
    with (
        owned_read_reference(server, binary) as reference,
        tmux_cxx.ServerConnection(server) as observer,
    ):
        source = observer.create_session("read-source", "/bin/cat")
        observer.rename_window(source.window, shared_name)
        other = observer.create_session("read-other", "/bin/cat")
        observer.rename_window(other.window, "other")
        shared = observer.link_window(source.window, other.id, 3)
        observer.create_window(source.id, 8, "eight", "/bin/cat")
        observer.create_window(source.id, 2, "two", "/bin/cat")
        first_split = observer.split_pane(
            source.pane, tmux_cxx.PaneSplitOrientation.LEFT_RIGHT, "/bin/cat"
        )
        second_split = observer.split_pane(
            source.pane, tmux_cxx.PaneSplitOrientation.LEFT_RIGHT, "/bin/cat"
        )
        observer.select_layout(source.window, tmux_cxx.WindowLayoutPreset.EVEN_VERTICAL)
        observer.select_pane(first_split.id)
        identities = [source.pane, second_split.id, first_split.id]
        assert [pane.id for pane in observer.panes(source.window)] == identities
        assert identities != sorted(identities)
        # Match the saved partition independently of older preset residual allocation.
        reference_layout = observer.window_layout(source.window).layout
        for arguments in (
            (
                "new-session",
                "-d",
                "-s",
                "read-source",
                "-n",
                shared_name.replace("#", "##"),
                "-x",
                "80",
                "-y",
                "24",
                "/bin/cat",
            ),
            ("set-option", "-g", "status", "off"),
            ("resize-window", "-t", "read-source:0", "-x", "80", "-y", "24"),
            (
                "new-session",
                "-d",
                "-s",
                "read-other",
                "-n",
                "other",
                "-x",
                "80",
                "-y",
                "24",
                "/bin/cat",
            ),
            ("link-window", "-d", "-s", "read-source:0", "-t", "read-other:3"),
            ("new-window", "-d", "-t", "read-source:8", "-n", "eight", "/bin/cat"),
            ("new-window", "-d", "-t", "read-source:2", "-n", "two", "/bin/cat"),
            ("split-window", "-h", "-t", "read-source:0.0", "/bin/cat"),
            ("split-window", "-h", "-t", "read-source:0.0", "/bin/cat"),
            ("select-layout", "-t", "read-source:0", reference_layout),
            ("select-pane", "-t", "read-source:0.2"),
        ):
            read_rows(reference, *arguments)

        before = read_metadata(observer)
        windows = read_rows(candidate, "lsw", "-a", "-F", window_format)
        expected_windows: list[list[str]] = []
        expected_panes: list[list[str]] = []
        for session in sorted(observer.sessions(), key=session_name):
            for ordinal, link in enumerate(observer.window_links(session.id)):
                window = observer.window(link.window)
                panes = observer.panes(window.id)
                active = str(int(link.id == session.link))
                expected_windows.append(
                    [
                        session.name,
                        str(link.index),
                        window.name,
                        f"@{window.id}",
                        active,
                        str(window.columns),
                        str(window.rows),
                        str(len(panes)),
                        str(ordinal),
                    ]
                )
                expected_panes.extend(
                    [
                        session.name,
                        str(link.index),
                        f"@{window.id}",
                        str(index),
                        f"%{pane.id}",
                        active,
                        str(int(pane.active)),
                        str(pane.top),
                        str(pane.left),
                        str(pane.rows),
                        str(pane.columns),
                        str(index),
                    ]
                    for index, pane in enumerate(panes)
                )
        assert windows == expected_windows
        upstream_windows = read_rows(reference, "lsw", "-a", "-F", window_format)
        assert [row[:3] + row[4:-1] for row in windows] == [
            row[:3] + row[4:-1] for row in upstream_windows
        ]
        assert [row[-1] for row in windows] == ["0", "1", "0", "1", "2"]
        assert [row[-1] for row in upstream_windows] == (
            ["5"] * 5 if fixture == "TMUX_CXX_MODERN_STOCK_CLIENT" else ["0", "1", "0", "1", "2"]
        )
        assert read_rows(candidate, "list-windows", "-t", source.name, "-F", "#{window_index}") == [
            ["0"],
            ["2"],
            ["8"],
        ]
        panes = read_rows(candidate, "lsp", "-a", "-F", pane_format)
        assert panes == expected_panes
        upstream_panes = read_rows(reference, "lsp", "-a", "-F", pane_format)
        assert [row[:2] + row[3:4] + row[5:-1] for row in panes] == [
            row[:2] + row[3:4] + row[5:-1] for row in upstream_panes
        ]
        assert [row[-1] for row in panes] == ["0", "0", "1", "2", "0", "1", "2", "0", "0"]
        assert [row[-1] for row in upstream_panes] == (
            ["1", "3", "3", "3", "3", "3", "3", "1", "1"]
            if fixture == "TMUX_CXX_MODERN_STOCK_CLIENT"
            else ["0", "0", "1", "2", "0", "1", "2", "0", "0"]
        )
        source_rows = [row for row in panes if row[:2] == [source.name, "0"]]
        linked_rows = [row for row in panes if row[:2] == [other.name, "3"]]
        assert [row[4] for row in source_rows] == [row[4] for row in linked_rows]
        assert [row[4] for row in upstream_panes if row[:2] == [source.name, "0"]] == [
            row[4] for row in upstream_panes if row[:2] == [other.name, "3"]
        ]
        assert [row[5] for row in source_rows] == ["1"] * 3
        assert [row[5] for row in linked_rows] == ["0"] * 3
        assert read_metadata(observer) == before

        observer.toggle_pane_zoom(first_split.id)
        read_rows(reference, "resize-pane", "-Z", "-t", "read-source:0.2")
        before_zoom_reads = read_metadata(observer)
        zoomed = read_rows(candidate, "list-panes", "-s", "-t", other.name, "-F", pane_format)
        upstream_zoomed = read_rows(
            reference, "list-panes", "-s", "-t", other.name, "-F", pane_format
        )
        assert [row[:2] + row[3:4] + row[5:-1] for row in zoomed] == [
            row[:2] + row[3:4] + row[5:-1] for row in upstream_zoomed
        ]
        assert [row[-1] for row in zoomed] == ["0", "0", "1", "2"]
        assert [row[-1] for row in upstream_zoomed] == (
            ["1", "3", "3", "3"]
            if fixture == "TMUX_CXX_MODERN_STOCK_CLIENT"
            else ["0", "0", "1", "2"]
        )
        linked_zoomed = [row for row in zoomed if row[1] == "3"]
        assert [row[4] for row in linked_zoomed] == [f"%{pane}" for pane in identities]
        for row, pane in zip(linked_zoomed, observer.panes(source.window), strict=True):
            assert row[7:11] == [
                str(pane.top),
                str(pane.left),
                str(pane.rows),
                str(pane.columns),
            ]
        assert observer.window_links(other.id)[1].id == shared.id
        assert read_metadata(observer) == before_zoom_reads


def session_name(session: tmux_cxx.SessionSnapshot) -> str:
    """Order all-session format rows by the stock session-name catalog key."""
    return session.name


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_stock_formats_expand_nested_context_without_reexpanding_values(
    server: str, fixture: str
) -> None:
    """Expand nested formats without re-expanding linked window names."""
    binary = os.environ[fixture]
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]
    name = "λ #{pane_id}, ##"
    expression = (
        "#{?#{==:#{window_index},3},#{?pane_active,chosen,other},wrong}"
        "\t##\t#,\t#{unknown_read_field}\t#{window_name}"
    )
    with (
        owned_read_reference(server, binary) as reference,
        tmux_cxx.ServerConnection(server) as observer,
    ):
        source = observer.create_session("format-source", "/bin/cat")
        observer.rename_window(source.window, name)
        other = observer.create_session("format-other", "/bin/cat")
        observer.link_window(source.window, other.id, 3)
        for arguments in (
            ("new-session", "-d", "-s", source.name, "-n", name.replace("#", "##"), "/bin/cat"),
            ("new-session", "-d", "-s", other.name, "/bin/cat"),
            ("link-window", "-d", "-s", "format-source:0", "-t", "format-other:3"),
        ):
            read_rows(reference, *arguments)
        before = read_metadata(observer)
        for endpoint in (candidate, reference):
            modern_reference = endpoint is reference and fixture == "TMUX_CXX_MODERN_STOCK_CLIENT"
            assert read_rows(
                endpoint, "display", "-p", "-t", "format-other:3.0", "-F", expression
            ) == [
                ["chosen", "#", ",", "", name],
            ]
            literal = "#S #{pane_id} ## #,"
            assert read_rows(
                endpoint, "display-message", "-p", "-l", "-t", "format-other:3.0", literal
            ) == [[literal]]
            assert read_rows(
                endpoint,
                "list-windows",
                "-a",
                "-f",
                "#{==:#{window_index},3}",
                "-F",
                "#{session_name}:#{window_index}\t#{line}",
            ) == [["format-other:3", "3" if modern_reference else "1"]]
            assert read_rows(
                endpoint,
                "list-panes",
                "-s",
                "-t",
                other.name,
                "-f",
                "#{==:#{window_index},3}",
                "-F",
                "#{window_index}.#{pane_index}\t#{line}",
            ) == [["3.0", "1" if modern_reference else "0"]]
            fields = dict(
                row[0].split("=", 1)
                for row in read_rows(endpoint, "display-message", "-a", "-t", "format-other:3.0")
            )
            assert fields["session_name"] == other.name
            assert fields["window_index"] == "3" and fields["pane_index"] == "0"
            assert fields["window_active"] == "0" and fields["pane_active"] == "1"
            assert fields["window_name"] == name
            assert fields["window_id"].startswith("@") and fields["pane_id"].startswith("%")
            if endpoint is candidate:
                assert fields["window_id"] == f"@{source.window}"
                assert fields["pane_id"] == f"%{source.pane}"
        assert read_metadata(observer) == before


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_stock_default_rows_report_native_layout_and_honest_pane_status(
    server: str, fixture: str
) -> None:
    """Format default rows from canonical layout and native history accounting."""
    binary = os.environ[fixture]
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]
    with (
        owned_read_reference(server, binary) as reference,
        tmux_cxx.ServerConnection(server) as observer,
    ):
        session = observer.create_session("read-default", "/bin/cat")
        observer.rename_window(session.window, "default")
        for arguments in (
            (
                "new-session",
                "-d",
                "-s",
                session.name,
                "-n",
                "default",
                "-x",
                "80",
                "-y",
                "24",
                "/bin/cat",
            ),
            ("set-option", "-g", "status", "off"),
            ("resize-window", "-t", "read-default:0", "-x", "80", "-y", "24"),
        ):
            read_rows(reference, *arguments)
        before = read_metadata(observer)
        candidate_windows = read_rows(candidate, "list-windows", "-t", session.name)
        layout = observer.window_layout(session.window)
        window = observer.window(session.window)
        assert layout.server_instance == observer.window_zoom(session.window).server_instance
        assert layout.window == window.id and layout.layout == layout.visible_layout
        assert candidate_windows == [
            [
                f"0: default* (1 panes) [{window.columns}x{window.rows}] "
                f"[layout {layout.layout}] @{window.id} (active)",
            ]
        ]
        upstream_layout = read_rows(
            reference,
            "display-message",
            "-p",
            "-t",
            session.name,
            "#{window_layout}\t#{window_id}",
        )[0]
        assert read_rows(reference, "list-windows", "-t", session.name) == [
            [
                f"0: default* (1 panes) [80x24] [layout {upstream_layout[0]}] "
                f"{upstream_layout[1]} (active)",
            ]
        ]
        candidate_panes = read_rows(candidate, "list-panes", "-t", "read-default:0")
        status = observer.pane_status(session.pane)
        pane = observer.panes(window.id)[0]
        assert status.server_instance == layout.server_instance and status.pane == pane.id
        assert status.history_size == 0 and status.history_limit == 1000
        assert status.history_bytes > 0 and not status.dead
        assert candidate_panes == [
            [
                f"0: [{pane.columns}x{pane.rows}] [history {status.history_size}/"
                f"{status.history_limit}, {status.history_bytes} bytes] %{pane.id} (active)",
            ]
        ]
        upstream_status = read_rows(
            reference,
            "display-message",
            "-p",
            "-t",
            session.name,
            "#{history_size}\t#{history_limit}\t#{history_bytes}\t#{pane_id}\t#{pane_dead}",
        )[0]
        assert upstream_status[0] == "0" and upstream_status[4] == "0"
        assert int(upstream_status[1]) > 0 and int(upstream_status[2]) >= 0
        assert read_rows(reference, "list-panes", "-t", "read-default:0") == [
            [
                f"0: [80x24] [history {upstream_status[0]}/{upstream_status[1]}, "
                f"{upstream_status[2]} bytes] {upstream_status[3]} (active)",
            ]
        ]
        assert read_metadata(observer) == before


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_stock_read_rejections_validate_empty_topology_before_effects(
    server: str, fixture: str
) -> None:
    """Reject malformed reads before effects and preserve stale display context."""
    binary = os.environ[fixture]
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]
    environment = stock_fixture_environment(binary)
    marker = Path(server).with_name("forbidden-format-job")

    def reject(*arguments: str) -> None:
        """Require one stock read to reject without producing partial result rows."""
        result = subprocess.run(
            [*candidate, *arguments], env=environment, capture_output=True, timeout=0.9
        )
        assert result.returncode != 0 and result.stderr
        assert result.stdout == b""

    assert not marker.exists()
    with (
        owned_read_reference(server, binary) as reference,
        tmux_cxx.ServerConnection(server) as observer,
    ):
        assert observer.sessions() == []
        reject("list-sessions", "-F", "#{pane_id")
        assert observer.sessions() == []
        session = observer.create_session("read-reject", "/bin/cat")
        read_rows(reference, "new-session", "-d", "-s", session.name, "/bin/cat")
        before = read_metadata(observer)
        for endpoint in (candidate, reference):
            for arguments in (
                ("list-windows", "-t", "read-missing"),
                ("list-panes", "-t", "read-missing:0"),
            ):
                result = subprocess.run(
                    [*endpoint, *arguments], env=environment, capture_output=True, timeout=0.9
                )
                assert result.returncode != 0 and result.stderr
                assert result.stdout == b""
            assert read_rows(
                endpoint,
                "display-message",
                "-p",
                "-t",
                "read-missing:7.9",
                "#{session_name}:#{window_id}:#{pane_id}",
            ) == [["::"]]
        for arguments in (
            ("list-windows", "-t", session.name, "-F"),
            ("list-windows", "-t", session.name, "-F", "one", "-F", "two"),
            ("list-panes", "-t", "read-reject:0", "-f", "1", "-f", "0"),
            ("list-panes", "-t", "read-reject:0", "-q"),
            ("display-message", "-p", "-t", "read-reject:0", "-F", "one", "two"),
            ("display-message", "-p", "-t", "read-reject:0", "-F", "#{==:one}"),
            (
                "display-message",
                "-p",
                "-t",
                "read-reject:0",
                "-F",
                f"#(printf forbidden > {shlex.quote(str(marker))})",
            ),
        ):
            reject(*arguments)
        assert not marker.exists()
        assert read_metadata(observer) == before
