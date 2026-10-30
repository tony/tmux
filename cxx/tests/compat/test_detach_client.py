"""Compare stock detachment, command tails, and persistent sessions on owned servers."""

import os
import subprocess
import termios
from collections.abc import Generator
from contextlib import contextmanager
from pathlib import Path

import pytest
import tmux_cxx

from tests.compat.test_stock_clients import read_control_until
from tests.conftest import run_stock_command, stock_fixture_environment


# Real reference servers and multiple attached clients belong in the outer loop.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_detach_control_clients_matches_stock(server: str, fixture: str) -> None:
    """Compare client selection, ready command tails, and departure with stock baselines."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    environment["TERM"] = "xterm-256color"
    reference_socket = Path(server).with_name("detach-reference")
    assert not reference_socket.exists()
    reference = [binary, "-f", "/dev/null", "-S", str(reference_socket)]
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]

    def run(endpoint: list[str], *arguments: str) -> bytes:
        """Require one bounded command to succeed on an owned endpoint."""
        return run_stock_command(endpoint, *arguments, environment=environment)

    def read_buffer(endpoint: list[str], name: str) -> bytes:
        """Inspect committed bytes through the native observer or the reference's stock command."""
        if endpoint is candidate:
            with tmux_cxx.ServerConnection(server) as observer:
                return observer.read_paste_buffer(name)
        return run(endpoint, "show-buffer", "-b", name)

    @contextmanager
    def attach(endpoint: list[str], session: str) -> Generator[subprocess.Popen[bytes]]:
        """Retain one identified control attachment until its departure or fixture cleanup."""
        client = subprocess.Popen(
            [*endpoint, "-C", "attach-session", "-t", session],
            env=environment,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
        try:
            assert client.stdout is not None
            read_control_until(client.stdout.fileno(), f" {session}\n".encode())
            yield client
        finally:
            if client.poll() is None:
                client.kill()
                client.wait(timeout=0.2)
            for stream in (client.stdin, client.stdout, client.stderr):
                if stream is not None:
                    stream.close()

    def submit(client: subprocess.Popen[bytes], command: bytes) -> None:
        """Send a complete control command without closing its input route."""
        assert client.stdin is not None
        client.stdin.write(command)
        client.stdin.flush()

    def departed(client: subprocess.Popen[bytes]) -> bytes:
        """Observe the exit record and successful process departure before inspecting effects."""
        assert client.stdout is not None and client.stderr is not None
        output = read_control_until(client.stdout.fileno(), b"%exit")
        assert client.wait(timeout=0.7) == 0, client.stderr.read()
        return output

    try:
        for endpoint in (candidate, reference):
            run(endpoint, "new-session", "-d", "-s", "detach-first", "/bin/cat")
            run(endpoint, "new-session", "-d", "-s", "detach-second", "/bin/cat")
            missing = subprocess.run(
                [*endpoint, "detach-client", "-s", "absent"],
                env=environment,
                capture_output=True,
                timeout=0.9,
            )
            assert missing.returncode != 0 and missing.stderr
            with attach(endpoint, "detach-first") as caller:
                assert caller.stdout is not None
                with (
                    attach(endpoint, "detach-first") as sibling,
                    attach(endpoint, "detach-second") as other,
                ):
                    submit(caller, b"detach-client -s absent; display-message -p noop-tail\n")
                    assert b"%error " not in read_control_until(
                        caller.stdout.fileno(), b"noop-tail\n"
                    )
                    submit(caller, b"detach-client -a; display-message -p others-tail\n")
                    assert b"%error " not in read_control_until(
                        caller.stdout.fileno(), b"others-tail\n"
                    )
                    departed(sibling)
                    departed(other)
                with attach(endpoint, "detach-second") as other:
                    identity = run(
                        endpoint, "display-message", "-p", "-t", "detach-second", "#{session_id}"
                    )
                    run(
                        endpoint,
                        "detach-client",
                        "-as",
                        identity.decode().strip(),
                        ";",
                        "set-buffer",
                        "-b",
                        "session-tail",
                        "kept",
                    )
                    departed(other)
                    assert read_buffer(endpoint, "session-tail") == b"kept"
                run(endpoint, "detach", ";", "set-buffer", "-b", "default-tail", "kept")
                departed(caller)
                assert read_buffer(endpoint, "default-tail") == b"kept"
            with (
                attach(endpoint, "detach-first") as caller,
                attach(endpoint, "detach-second") as other,
            ):
                submit(
                    caller,
                    b"detach; display-message -p 'target-#{session_name}'; detach; "
                    b"set-buffer -b self-tail kept\ndisplay-message -p later-root\n",
                )
                output = departed(caller)
                assert b"target-detach-first\n" in output
                assert b"later-root\n" in output and b"%error " not in output
                assert output.count(b"%begin ") == output.count(b"%end ") == 5
                assert read_buffer(endpoint, "self-tail") == b"kept"
                submit(other, b"display-message -p other-survives\n")
                assert other.stdout is not None
                read_control_until(other.stdout.fileno(), b"other-survives\n")
                run(endpoint, "detach-client", "-s", "detach-second")
                departed(other)
            for tail, target in (
                (b"attach-session -t detach-second", b"detach-second"),
                (b"new-session -s detach-created /bin/cat", b"detach-created"),
            ):
                with attach(endpoint, "detach-first") as caller:
                    submit(
                        caller,
                        b"detach; " + tail + b"; display-message -p 'after-#{session_name}'\n",
                    )
                    output = departed(caller)
                    assert b"after-" + target + b"\n" in output and b"%error " not in output
                    run(endpoint, "has-session", "-t", target.decode())
            for request_first in (False, True):
                with (
                    attach(endpoint, "detach-first") as caller,
                    attach(endpoint, "detach-second") as signaler,
                ):
                    name = "resumed-first" if request_first else "resumed-later"
                    submit(caller, f"wait-for detach-ready; set-buffer -b {name} kept\n".encode())
                    assert caller.stdout is not None
                    read_control_until(caller.stdout.fileno(), b"%end ")
                    after_signal = b"" if request_first else b"; detach-client -s detach-first"
                    submit(
                        signaler,
                        b"wait-for detach-gate; wait-for -S detach-ready" + after_signal + b"\n",
                    )
                    assert signaler.stdout is not None
                    read_control_until(signaler.stdout.fileno(), b"%end ")
                    before_signal = (
                        ["detach-client", "-s", "detach-first", ";"] if request_first else []
                    )
                    run(endpoint, *before_signal, "wait-for", "-S", "detach-gate")
                    departed(caller)
                    assert read_buffer(endpoint, name) == b"kept"
                    run(endpoint, "detach-client", "-s", "detach-second")
                    departed(signaler)
            master, slave = os.openpty()
            original = termios.tcgetattr(slave)
            terminal = subprocess.Popen(
                [
                    *endpoint,
                    "attach-session",
                    "-t",
                    "detach-first",
                    ";",
                    "detach-client",
                    ";",
                    "set-buffer",
                    "-b",
                    "terminal-tail",
                    "kept",
                ],
                env=environment,
                stdin=slave,
                stdout=slave,
                stderr=subprocess.PIPE,
            )
            try:
                assert terminal.stderr is not None
                assert terminal.wait(timeout=0.7) == 0, terminal.stderr.read()
                assert termios.tcgetattr(slave) == original
                assert read_buffer(endpoint, "terminal-tail") == b"kept"
            finally:
                if terminal.poll() is None:
                    terminal.kill()
                    terminal.wait(timeout=0.2)
                if terminal.stderr is not None:
                    terminal.stderr.close()
                os.close(slave)
                os.close(master)
            for session in ("detach-first", "detach-second"):
                run(endpoint, "has-session", "-t", session)
    finally:
        if reference_socket.exists():
            run(reference, "kill-server")
        reference_socket.unlink(missing_ok=True)
