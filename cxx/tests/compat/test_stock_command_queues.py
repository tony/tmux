"""Prove owned stock-client queues suspend independently and preserve command groups."""

import fcntl
import hashlib
import os
import shlex
import socket
import struct
import subprocess
import sys
import termios
from collections.abc import Generator
from contextlib import contextmanager, suppress
from pathlib import Path

import pytest
import tmux_cxx

from tests.compat.test_stock_clients import (
    command_frame,
    identify_command_peer,
    identify_terminal_peer,
    read_control_until,
    read_terminal_until,
    receive_stock_frame,
)
from tests.conftest import run_stock_command, stock_fixture_environment


@contextmanager
def attached_control(
    endpoint: list[str], environment: dict[str, str], session: str
) -> Generator[subprocess.Popen[bytes]]:
    """Own an attached stock control client and close its input before bounded process cleanup."""
    with subprocess.Popen(
        [*endpoint, "-C", "attach-session", "-t", session],
        env=environment,
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    ) as client:
        assert client.stdin is not None and client.stdout is not None
        try:
            startup = read_control_until(client.stdout.fileno(), b"%end ")
            assert b"%error " not in startup
            yield client
        finally:
            if client.poll() is None:
                with suppress(BrokenPipeError):
                    client.stdin.write(b"\n")
                    client.stdin.flush()
                try:
                    client.communicate(timeout=0.85)
                except subprocess.TimeoutExpired:
                    client.kill()
                    client.communicate(timeout=0.15)
                    raise
            assert client.returncode == 0


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_stock_startup_group_consumes_signal_before_later_effects(
    server: str, fixture: str
) -> None:
    """Both stock clients consume an earlier signal and execute the remaining startup group once."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    endpoint = [binary, "-N", "-f", "/dev/null", "-S", server]
    output = run_stock_command(
        endpoint,
        "wait-for",
        "-S",
        "startup-gate",
        ";",
        "wait-for",
        "startup-gate",
        ";",
        "new-session",
        "-d",
        "-s",
        "queued",
        "/bin/cat",
        ";",
        "display-message",
        "-p",
        "-t",
        "queued",
        "#{session_name}",
        ";",
        "display-message",
        "-p",
        "-l",
        "second-output",
        environment=environment,
    )
    assert output == b"queued\nsecond-output\n"
    with tmux_cxx.ServerConnection(server) as observer:
        assert [session.name for session in observer.sessions()] == ["queued"]


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_waiting_stock_queue_allows_sibling_progress(server: str, fixture: str) -> None:
    """An early wait guard leaves its suffix suspended while a sibling mutates and signals."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    endpoint = [binary, "-N", "-f", "/dev/null", "-S", server]
    with tmux_cxx.ServerConnection(server) as observer:
        session = observer.create_session("before", "/bin/cat")
        target = f"${session.id}"
        with (
            attached_control(endpoint, environment, target) as waiting,
            attached_control(endpoint, environment, target) as sibling,
        ):
            assert waiting.stdin is not None and waiting.stdout is not None
            assert sibling.stdin is not None and sibling.stdout is not None
            waiting.stdin.write(
                f"wait-for release ; rename-session -t {target} after ; "
                f"display-message -p -t {target} queue-resumed\n"
                "display-message -p later-line\n".encode()
            )
            waiting.stdin.flush()
            early = read_control_until(waiting.stdout.fileno(), b"%end ")
            assert b"%error " not in early
            assert b"queue-resumed" not in early and b"later-line" not in early

            sibling.stdin.write(
                f"rename-session -t {target} middle ; display-message -p sibling-ready\n".encode()
            )
            sibling.stdin.flush()
            progressed = read_control_until(sibling.stdout.fileno(), b"sibling-ready\n%end ")
            assert b"%error " not in progressed
            assert observer.sessions()[0].name == "middle"

            sibling.stdin.write(b"wait-for -S release ; display-message -p signalled\n")
            sibling.stdin.flush()
            signalled = read_control_until(sibling.stdout.fileno(), b"signalled\n%end ")
            assert b"%error " not in signalled
            resumed = read_control_until(waiting.stdout.fileno(), b"later-line\n%end ")
            assert resumed.count(b"queue-resumed\n") == 1
            assert b"%error " not in resumed
            assert observer.sessions()[0].name == "after"


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_waiting_stock_paste_resumes_original_buffer(
    server: str, fixture: str, tmp_path: Path
) -> None:
    """PTY readiness resumes captured bytes while another client changes the buffer store."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    endpoint = [binary, "-N", "-f", "/dev/null", "-S", server]
    release = tmp_path / "read-input"
    os.mkfifo(release)
    digest_input = (
        "import hashlib, sys; "
        "assert len(sys.stdin.buffer.read(262144)) == 262144; "
        "print(hashlib.sha256(sys.stdin.buffer.read(262144)).hexdigest(), flush=True); "
        "sys.stdin.buffer.read(1)"
    )
    with (
        os.fdopen(os.open(release, os.O_RDWR | os.O_NONBLOCK), "wb", buffering=0) as gate,
        tmux_cxx.ServerConnection(server) as observer,
    ):
        session = observer.create_session(
            "waiting-paste",
            "stty raw -echo; printf paste-ready; "
            f"read release < {shlex.quote(str(release))}; "
            f"exec {shlex.quote(sys.executable)} -c {shlex.quote(digest_input)}",
        )
        observer.wait_pane_output(session.pane, b"paste-ready", 500)
        observer.set_paste_buffer("prefill", b"x" * 262144)
        observer.paste_buffer_into_pane("prefill", session.pane)
        selected = b"p" * (262144 - len(b"captured-paste")) + b"captured-paste"
        original = observer.add_paste_buffer(selected)
        assert original is not None
        with subprocess.Popen(
            [
                *endpoint,
                "-C",
                "paste-buffer",
                "-t",
                f"%{session.pane}",
                ";",
                "display-message",
                "-p",
                "paste-admitted",
            ],
            env=environment,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        ) as client:
            assert client.stdout is not None
            try:
                early = read_control_until(client.stdout.fileno(), b"%end ")
                assert b"%error " not in early and b"paste-admitted" not in early
                assert client.poll() is None
                observer.delete_paste_buffer(original.name)
                observer.add_paste_buffer(b"replacement-paste")
                assert (
                    run_stock_command(
                        endpoint, "display-message", "-p", "sibling-ready", environment=environment
                    )
                    == b"sibling-ready\n"
                )
                gate.write(b"release\n")
                output = read_control_until(client.stdout.fileno(), b"paste-admitted\n%end ")
                remaining, error = client.communicate(timeout=0.85)
                output += remaining
                assert client.returncode == 0, error
                assert output.count(b"paste-admitted\n") == 1 and b"%error " not in output
                observer.wait_pane_output(
                    session.pane, hashlib.sha256(selected).hexdigest().encode(), 500
                )
            finally:
                if client.poll() is None:
                    client.kill()
                    client.communicate(timeout=0.15)


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_stock_group_preparation_and_live_targets(server: str, fixture: str) -> None:
    """Prepare whole groups; runtime errors preserve prior effects and skip their suffixes."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    endpoint = [binary, "-N", "-f", "/dev/null", "-S", server]
    with tmux_cxx.ServerConnection(server) as observer:
        session = observer.create_session("before", "/bin/cat")
        target = f"${session.id}"
        rejected = subprocess.run(
            [*endpoint, "rename-session", "-t", target, "parsed-too-soon", ";", "absent-command"],
            env=environment,
            capture_output=True,
            timeout=0.9,
        )
        assert rejected.returncode == 1
        assert observer.sessions()[0].name == "before"
        with attached_control(endpoint, environment, target) as client:
            assert client.stdin is not None and client.stdout is not None
            client.stdin.write(
                f"rename-session -t {target} first ; has-session -t missing ; "
                "rename-session -t first skipped\n"
                "display-message -p -t first '#{session_name}'\n".encode()
            )
            client.stdin.flush()
            records = read_control_until(client.stdout.fileno(), b"first\n%end ")
            assert records.count(b"%error ") == 1
            assert observer.sessions()[0].name == "first"


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_stock_control_keeps_literal_semicolons(server: str, fixture: str) -> None:
    """Quoted and escaped semicolons remain command arguments rather than command separators."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    endpoint = [binary, "-N", "-f", "/dev/null", "-S", server]
    with tmux_cxx.ServerConnection(server) as observer:
        session = observer.create_session("literal", "/bin/cat")
        with attached_control(endpoint, environment, f"${session.id}") as client:
            assert client.stdin is not None and client.stdout is not None
            client.stdin.write(b"display-message -p -l ';' ; display-message -p -l \\;\n")
            client.stdin.flush()
            first = read_control_until(client.stdout.fileno(), b";\n%end ")
            if first.count(b";\n%end ") == 1:
                first += read_control_until(client.stdout.fileno(), b";\n%end ")
            assert first.count(b";\n%end ") == 2
            assert b"%error " not in first


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_waiting_stock_startup_can_cancel_from_control_input(server: str, fixture: str) -> None:
    """Blank control input cancels a suspended startup group and preserves existing sessions."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    endpoint = [binary, "-N", "-f", "/dev/null", "-S", server]
    with tmux_cxx.ServerConnection(server) as observer:
        observer.create_session("persistent", "/bin/cat")
        with subprocess.Popen(
            [
                *endpoint,
                "-C",
                "wait-for",
                "cancel-startup",
                ";",
                "kill-session",
                "-t",
                "persistent",
            ],
            env=environment,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        ) as client:
            assert client.stdin is not None and client.stdout is not None
            try:
                early = read_control_until(client.stdout.fileno(), b"%end ")
                assert b"%error " not in early
                client.stdin.write(b"\n")
                client.stdin.flush()
                output, error = client.communicate(timeout=0.85)
                assert client.returncode == 0, error
                assert b"%exit" in output
                assert [session.name for session in observer.sessions()] == ["persistent"]
                run_stock_command(
                    endpoint, "wait-for", "-S", "cancel-startup", environment=environment
                )
                assert [session.name for session in observer.sessions()] == ["persistent"]
            finally:
                if client.poll() is None:
                    client.kill()
                    client.communicate(timeout=0.15)


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_stock_group_preserves_stdout_before_runtime_stderr(server: str, fixture: str) -> None:
    """A later runtime error retains earlier stdout and skips only its own group suffix."""
    binary = os.environ[fixture]
    result = subprocess.run(
        [
            binary,
            "-N",
            "-f",
            "/dev/null",
            "-S",
            server,
            "display-message",
            "-p",
            "-l",
            "before-error",
            ";",
            "has-session",
            "-t",
            "missing",
            ";",
            "display-message",
            "-p",
            "-l",
            "skipped",
        ],
        env=stock_fixture_environment(binary),
        capture_output=True,
        timeout=0.9,
    )
    assert result.returncode == 1
    assert result.stdout == b"before-error\n"
    assert result.stderr == b"session no longer exists\n"
    assert b"skipped" not in result.stdout + result.stderr


def test_stock_error_uses_the_standard_stderr_stream(server: str) -> None:
    """Preserve stream identity two for stderr, including when stdout was never opened."""
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as peer:
        peer.settimeout(0.7)
        peer.connect(server)
        identify_command_peer(
            peer, initial_command=command_frame([b"has-session", b"-t", b"missing"])
        )
        assert receive_stock_frame(peer) == (303, struct.pack("<III", 2, 2, 0))
        peer.sendall(struct.pack("<IIIIII", 305, 24, 8, os.getpid(), 2, 0))
        assert receive_stock_frame(peer) == (
            304,
            struct.pack("<I", 2) + b"session no longer exists\n",
        )
        assert receive_stock_frame(peer) == (306, struct.pack("<I", 2))
        assert receive_stock_frame(peer) == (203, struct.pack("<I", 1))


def test_stock_inflight_resize_keeps_detach_handshake(server: str) -> None:
    """A resize already sent by an attached client cannot abort its pending detach handshake."""
    master, slave = os.openpty()
    try:
        with (
            tmux_cxx.ServerConnection(server) as observer,
            socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as peer,
        ):
            session = observer.create_session("resize-detach", "/bin/cat")
            peer.settimeout(0.7)
            peer.connect(server)
            identify_terminal_peer(peer, slave)
            peer.sendall(command_frame([b"attach", b"-t", b"resize-detach"]))
            assert receive_stock_frame(peer) == (207, b"")
            observer.detach_client(observer.clients()[0].id)
            assert receive_stock_frame(peer) == (201, b"resize-detach\0")
            peer.sendall(
                struct.pack("<IIII", 208, 16, 8, os.getpid())
                + struct.pack("<IIII", 205, 16, 8, os.getpid())
            )
            assert receive_stock_frame(peer) == (204, b"")
            assert observer.sessions()[0].id == session.id
    finally:
        os.close(slave)
        os.close(master)


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_stock_attachment_keeps_waiting_suffix_and_preflights_printing(
    server: str, fixture: str
) -> None:
    """Resume an attached waiting suffix and reject unsupported printing before effects."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    endpoint = [binary, "-N", "-f", "/dev/null", "-S", server]
    with tmux_cxx.ServerConnection(server) as observer:
        session = observer.create_session(
            "attached-queue", "printf 'queued-attached\\n'; exec /bin/cat"
        )
        observer.wait_pane_output(session.pane, b"queued-attached", 500)
        target = f"${session.id}"
        rejected = subprocess.run(
            [
                *endpoint,
                "rename-session",
                "-t",
                target,
                "must-not-change",
                ";",
                "attach-session",
                "-t",
                target,
                ";",
                "display-message",
                "-p",
                "-l",
                "unsupported-after-attach",
            ],
            env=environment,
            capture_output=True,
            timeout=0.9,
        )
        assert rejected.returncode == 1
        assert observer.sessions()[0].name == "attached-queue"
        assert observer.clients() == []

        preceding_output = subprocess.run(
            [
                *endpoint,
                "rename-session",
                "-t",
                target,
                "must-not-change",
                ";",
                "display-message",
                "-p",
                "-l",
                "unsupported-before-attach",
                ";",
                "attach-session",
                "-t",
                target,
            ],
            env=environment,
            capture_output=True,
            timeout=0.9,
        )
        assert preceding_output.returncode == 1
        assert preceding_output.stdout == b""
        assert observer.sessions()[0].name == "attached-queue"
        assert observer.clients() == []

        master, slave = os.openpty()
        fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 10, 40, 0, 0))
        inspection = os.dup(slave)
        original = termios.tcgetattr(inspection)
        try:
            with subprocess.Popen(
                [
                    *endpoint,
                    "attach-session",
                    "-t",
                    target,
                    ";",
                    "wait-for",
                    "attached-suffix",
                    ";",
                    "rename-session",
                    "-t",
                    target,
                    "after-attachment",
                    ";",
                    "wait-for",
                    "-S",
                    "attached-suffix-complete",
                ],
                env=environment,
                stdin=slave,
                stdout=slave,
                stderr=subprocess.PIPE,
            ) as client:
                os.close(slave)
                slave = -1
                try:
                    rendered = read_terminal_until(master, b"queued-attached")
                    assert b"\x1b[?1049h" in rendered
                    assert observer.sessions()[0].name == "attached-queue"
                    attached = observer.clients()[0]
                    assert attached.session == session.id
                    run_stock_command(
                        endpoint, "wait-for", "-S", "attached-suffix", environment=environment
                    )
                    run_stock_command(
                        endpoint, "wait-for", "attached-suffix-complete", environment=environment
                    )
                    assert observer.sessions()[0].name == "after-attachment"
                    observer.detach_client(attached.id)
                    assert client.wait(timeout=0.7) == 0, (
                        client.stderr.read() if client.stderr is not None else b""
                    )
                finally:
                    if client.poll() is None:
                        client.kill()
                        client.wait(timeout=0.15)
            assert termios.tcgetattr(inspection)[:4] == original[:4]
            assert observer.sessions()[0].id == session.id
        finally:
            if slave != -1:
                os.close(slave)
            os.close(inspection)
            os.close(master)
