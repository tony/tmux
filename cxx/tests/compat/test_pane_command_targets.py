"""Compare execution-time pane defaults with owned stock tmux servers."""

import os
import subprocess
from pathlib import Path

import pytest
import tmux_cxx

from tests.conftest import run_stock_command, stock_fixture_environment


# Independent reference servers and suspended command groups belong in the outer loop.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_omitted_pane_targets_retain_queued_membership(server: str, fixture: str) -> None:
    """Adjust the queued pane and layout after another client changes selection."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    reference_socket = Path(server).with_name("pane-target-reference")
    assert not reference_socket.exists()
    reference = [binary, "-f", "/dev/null", "-S", str(reference_socket)]
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]

    def run(endpoint: list[str], *arguments: str) -> bytes:
        """Run one command against an owned endpoint, preserving its real exit status."""
        return run_stock_command(endpoint, *arguments, environment=environment)

    try:
        run(reference, "new-session", "-d", "-s", "pane-source", "/bin/cat")
        run(reference, "new-session", "-d", "-s", "pane-other", "/bin/cat")
        run(reference, "link-window", "-d", "-s", "pane-source:0", "-t", "pane-other:7")
        reference_pane = run(
            reference, "display-message", "-p", "-t", "pane-source:0", "#{pane_id}"
        )
        run(reference, "split-window", "-h", "-t", reference_pane.decode().strip(), "/bin/cat")
        reference_active = (
            run(reference, "display-message", "-p", "-t", "pane-source:0", "#{pane_id}")
            .decode()
            .strip()
        )
        with tmux_cxx.ServerConnection(server) as observer:
            source = observer.create_session("pane-source", "/bin/cat")
            other = observer.create_session("pane-other", "/bin/cat")
            observer.link_window(source.window, other.id, 7)
            active = observer.split_pane(
                source.pane, tmux_cxx.PaneSplitOrientation.LEFT_RIGHT, "/bin/cat"
            )
            steps = (
                ("select-window", "-t", "pane-other:7"),
                ("wait-for", "-S", "pane-target-entered"),
                ("wait-for", "pane-target-release"),
                ("copy-mode",),
                ("send", "-X", "-N", "7", "begin-selection"),
                ("resize-pane", "-x", "27"),
                ("display-message", "-p", "#{pane_width}"),
                ("resize-pane", "-R", "2"),
                ("display-message", "-p", "#{pane_width}"),
                ("resize-pane", "-Z"),
                ("display-message", "-p", "#{window_zoomed_flag}:#{pane_index}"),
                ("resize-pane", "-Z"),
                ("select-layout", "even-vertical"),
                ("next-layout",),
                ("previous-layout",),
                ("selectl", "-p"),
                ("select-layout", "-n"),
                ("display-message", "-p", "#{pane_width}"),
                ("select-pane",),
                ("split-window", "-h", "/bin/cat"),
                ("display-message", "-p", "#{session_name}:#{window_index}:#{pane_index}"),
            )
            arguments = [argument for step in steps for argument in (*step, ";")][:-1]
            for endpoint, original_pane in (
                (candidate, f"%{source.pane}"),
                (reference, reference_pane.decode().strip()),
            ):
                with subprocess.Popen(
                    [*endpoint, *arguments],
                    env=environment,
                    stdout=subprocess.PIPE,
                    stderr=subprocess.PIPE,
                ) as caller:
                    try:
                        run(endpoint, "wait-for", "pane-target-entered")
                        run(endpoint, "select-pane", "-t", original_pane)
                        run(endpoint, "wait-for", "-S", "pane-target-release")
                        output, error = caller.communicate(timeout=0.9)
                        assert caller.returncode == 0 and not error, error
                        assert output == b"27\n25\n1:1\n80\npane-other:7:2\n"
                    finally:
                        if caller.poll() is None:
                            caller.kill()
                            caller.communicate(timeout=0.9)
            assert len(observer.panes(source.window)) == 3
            assert len(observer.panes(other.window)) == 1
            # Splitting clears selection on resize; copy mode still belongs to the queued pane.
            assert observer.copy_mode(active.id).mode is not None
            assert observer.copy_mode(source.pane).mode is None
            assert (
                run(
                    reference,
                    "display-message",
                    "-p",
                    "-t",
                    reference_active,
                    "#{pane_in_mode}",
                )
                == b"1\n"
            )
            assert (
                run(
                    reference,
                    "display-message",
                    "-p",
                    "-t",
                    reference_pane.decode().strip(),
                    "#{pane_in_mode}",
                )
                == b"0\n"
            )
    finally:
        if reference_socket.exists():
            run(reference, "kill-server")
        reference_socket.unlink(missing_ok=True)


# Waiting relative targets require independent real clients and belong in the outer loop.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_relative_pane_targets_follow_active_pane(server: str, fixture: str) -> None:
    """Wrap from live pane selection while retaining the waiting command's window membership."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    reference_socket = Path(server).with_name("pane-offset-reference")
    assert not reference_socket.exists()
    reference = [binary, "-f", "/dev/null", "-S", str(reference_socket)]
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]

    def run(endpoint: list[str], *arguments: str) -> bytes:
        """Execute against the owned endpoint with the fixture's bounded command helper."""
        return run_stock_command(endpoint, *arguments, environment=environment)

    try:
        run(reference, "new-session", "-d", "-s", "offset-source", "/bin/cat")
        run(reference, "new-session", "-d", "-s", "offset-other", "/bin/cat")
        run(reference, "link-window", "-d", "-s", "offset-source:0", "-t", "offset-other:7")
        first = (
            run(reference, "display-message", "-p", "-t", "offset-source:0", "#{pane_id}")
            .decode()
            .strip()
        )
        last = (
            run(reference, "split-window", "-h", "-P", "-F", "#{pane_id}", "-t", first, "/bin/cat")
            .decode()
            .strip()
        )
        run(reference, "split-window", "-h", "-t", first, "/bin/cat")
        with tmux_cxx.ServerConnection(server) as observer:
            source = observer.create_session("offset-source", "/bin/cat")
            other = observer.create_session("offset-other", "/bin/cat")
            observer.link_window(source.window, other.id, 7)
            last_pane = observer.split_pane(
                source.pane, tmux_cxx.PaneSplitOrientation.LEFT_RIGHT, "/bin/cat"
            )
            observer.split_pane(source.pane, tmux_cxx.PaneSplitOrientation.LEFT_RIGHT, "/bin/cat")
            steps = [
                ("select-window", "-t", "offset-other:7"),
                ("wait-for", "-S", "offset-entered"),
                ("wait-for", "offset-release"),
            ]
            for target in (":.+3", ":.+", ":.-2", ":.-", ":.+2"):
                steps.extend(
                    (
                        ("select-pane", "-t", target),
                        ("display-message", "-p", "#{session_name}:#{window_index}:#{pane_index}"),
                    )
                )
            arguments = [argument for step in steps for argument in (*step, ";")][:-1]
            for endpoint, active in ((reference, last), (candidate, f"%{last_pane.id}")):
                run(endpoint, "select-pane", "-t", ":.+3")
                with subprocess.Popen(
                    [*endpoint, *arguments],
                    env=environment,
                    stdout=subprocess.PIPE,
                    stderr=subprocess.PIPE,
                ) as caller:
                    try:
                        run(endpoint, "wait-for", "offset-entered")
                        run(endpoint, "select-pane", "-t", active)
                        run(endpoint, "select-window", "-t", "offset-other:0")
                        run(endpoint, "wait-for", "-S", "offset-release")
                        output, error = caller.communicate(timeout=0.9)
                        assert caller.returncode == 0 and not error, error
                        assert output == (
                            b"offset-other:7:1\noffset-other:7:0\noffset-other:7:1\n"
                            b"offset-other:7:0\noffset-other:7:2\n"
                        )
                    finally:
                        if caller.poll() is None:
                            caller.kill()
                            caller.communicate(timeout=0.9)
            assert len(observer.panes(source.window)) == 3
            assert len(observer.panes(other.window)) == 1
    finally:
        if reference_socket.exists():
            run(reference, "kill-server")
        reference_socket.unlink(missing_ok=True)
