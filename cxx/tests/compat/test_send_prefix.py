"""Compare prefix ownership, mode routing, and delivered bytes with owned stock servers."""

import os
import shlex
from pathlib import Path

import pytest
import tmux_cxx

from tests.conftest import run_stock_command, stock_fixture_environment


# Independent reference servers and PTY delivery belong in the outer loop.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_send_prefix_matches_stock_session_and_mode_ownership(server: str, fixture: str) -> None:
    """Compare shared-pane activity, queued memberships, and both prefixes through real clients."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    reference_socket = Path(server).with_name("prefix-reference")
    assert not reference_socket.exists()
    reference = [binary, "-f", "/dev/null", "-S", str(reference_socket)]
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]

    def run(endpoint: list[str], *arguments: str) -> bytes:
        """Execute against an owned endpoint with bounded client lifetime."""
        return run_stock_command(endpoint, *arguments, environment=environment)

    try:
        with tmux_cxx.ServerConnection(server) as observer:
            source = observer.create_session("prefix-source", "/bin/cat")
            other = observer.create_session("prefix-other", "/bin/cat")
            observer.link_window(source.window, other.id, 7)
            run(reference, "new-session", "-d", "-s", "prefix-source", "/bin/cat")
            run(reference, "new-session", "-d", "-s", "prefix-other", "/bin/cat")
            run(reference, "link-window", "-d", "-s", "prefix-source:0", "-t", "prefix-other:7")
            reference_pane = (
                run(reference, "display-message", "-p", "-t", "prefix-source:0", "#{pane_id}")
                .decode()
                .strip()
            )
            for endpoint, pane in ((candidate, f"%{source.pane}"), (reference, reference_pane)):
                run(endpoint, "set-option", "-t", "prefix-source", "prefix", "None")
                run(endpoint, "set-option", "-t", "prefix-other", "prefix", "q")
                run(endpoint, "set-option", "-w", "-t", "prefix-source:0", "mode-keys", "vi")
                run(endpoint, "copy-mode", "-t", pane)
                run(endpoint, "send-prefix", "-t", pane)
                if endpoint is candidate:
                    assert observer.copy_mode(source.pane).mode is None
                else:
                    assert (
                        run(endpoint, "display-message", "-p", "-t", pane, "#{pane_in_mode}")
                        == b"0\n"
                    )
                run(endpoint, "copy-mode", "-t", pane)
                output = run(
                    endpoint,
                    "select-window",
                    "-t",
                    "prefix-other:7",
                    ";",
                    "send-prefix",
                    ";",
                    "display-message",
                    "-p",
                    "#{session_name}:#{window_index}",
                )
                assert output == b"prefix-other:7\n"
                if endpoint is candidate:
                    assert observer.copy_mode(source.pane).mode is None
                else:
                    assert (
                        run(endpoint, "display-message", "-p", "-t", pane, "#{pane_in_mode}")
                        == b"0\n"
                    )

            for name, endpoint in (("candidate", candidate), ("reference", reference)):
                capture = Path(server).with_name(f"prefix-{name}.bytes")
                assert not capture.exists()
                signal_client = [
                    "env",
                    f"LD_LIBRARY_PATH={environment.get('LD_LIBRARY_PATH', '')}",
                    *endpoint,
                ]
                ready = shlex.join([*signal_client, "wait-for", "-S", "prefix-ready"])
                delivered = shlex.join([*signal_client, "wait-for", "-S", "prefix-delivered"])
                program = (
                    f"stty raw -echo; {ready}; "
                    f"dd bs=1 count=2 of={shlex.quote(str(capture))} status=none; "
                    f"{delivered}; exec /bin/cat"
                )
                run(endpoint, "new-session", "-d", "-s", "prefix-bytes", program)
                run(endpoint, "wait-for", "prefix-ready")
                pane = (
                    run(endpoint, "display-message", "-p", "-t", "prefix-bytes:0", "#{pane_id}")
                    .decode()
                    .strip()
                )
                run(endpoint, "set-option", "-t", "prefix-bytes", "prefix", "p")
                run(endpoint, "set-option", "-t", "prefix-bytes", "prefix2", "q")
                run(
                    endpoint,
                    "send-prefix",
                    "-t",
                    pane,
                    ";",
                    "send-prefix",
                    "-2",
                    "-t",
                    pane,
                    ";",
                    "wait-for",
                    "prefix-delivered",
                )
                assert capture.read_bytes() == b"pq"
    finally:
        if reference_socket.exists():
            run(reference, "kill-server")
        reference_socket.unlink(missing_ok=True)
