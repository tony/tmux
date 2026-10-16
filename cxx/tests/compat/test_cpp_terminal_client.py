"""Exercise the C++ terminal client against owned C++ and pinned stock servers."""

import fcntl
import os
import re
import selectors
import signal
import struct
import subprocess
import termios
from collections.abc import Generator
from contextlib import contextmanager, suppress
from pathlib import Path

import pytest
import tmux_cxx

from tests.compat.test_stock_clients import discard_terminal_output, read_terminal_until
from tests.compat.test_stock_reads import owned_read_reference
from tests.conftest import (
    OwnedServer,
    fixture_environment,
    launch_server,
    run_stock_command,
    stock_fixture_environment,
)


@contextmanager
def terminal_server(
    socket: Path, target: str
) -> Generator[tuple[list[str], str | None, OwnedServer | None]]:
    """Own one server endpoint and select its declared terminal-client wire profile."""
    if target == "cxx":
        daemon = launch_server(socket)
        binary = os.environ["TMUX_CXX_MODERN_STOCK_CLIENT"]
        endpoint = [binary, "-N", "-f", "/dev/null", "-S", str(socket)]
        try:
            yield endpoint, None, daemon
        finally:
            daemon.stop()
    else:
        fixture, profile = {
            "3.4": ("TMUX_CXX_STOCK_CLIENT", "imsg-16-linux-x86_64"),
            "3.7": ("TMUX_CXX_MODERN_STOCK_CLIENT", "imsg-32-linux-x86_64"),
        }[target]
        with owned_read_reference(str(socket), os.environ[fixture]) as endpoint:
            yield endpoint, profile, None


@contextmanager
def terminal_client(
    socket: str,
    profile: str | None,
    target: str,
    *,
    stock_binary: str | None = None,
    startup_commands: tuple[str, ...] = (),
) -> Generator[tuple[int, int, subprocess.Popen[bytes]]]:
    """Own a real terminal attachment and verify complete terminal restoration after its exit."""
    master, slave = os.openpty()
    inspection = os.dup(slave)
    try:
        fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 8, 60, 0, 0))
        original_mode = termios.tcgetattr(inspection)
        original_flags = fcntl.fcntl(inspection, fcntl.F_GETFL)
        if stock_binary is None:
            arguments = [os.environ["TMUX_CXX_DAEMON"], "--socket", socket]
            if profile is not None:
                arguments.extend(["--profile", profile])
            environment = fixture_environment()
        else:
            arguments = [stock_binary, "-N", "-f", "/dev/null", "-S", socket]
            environment = stock_fixture_environment(stock_binary)
        arguments.extend(["attach", "-t", target])
        arguments.extend(startup_commands)
        environment["TERM"] = "xterm-256color"
        with subprocess.Popen(
            arguments,
            stdin=slave,
            stdout=slave,
            stderr=subprocess.PIPE,
            env=environment,
        ) as client:
            os.close(slave)
            slave = -1
            try:
                yield master, inspection, client
            finally:
                if client.poll() is None:
                    client.kill()
                    client.communicate(timeout=0.15)
                else:
                    assert termios.tcgetattr(inspection) == original_mode
                    assert fcntl.fcntl(inspection, fcntl.F_GETFL) == original_flags
    finally:
        if slave >= 0:
            os.close(slave)
        os.close(master)
        os.close(inspection)


def client_marker(master: int, client: subprocess.Popen[bytes], marker: bytes) -> bytes:
    """Await real rendered output and preserve early client diagnostics when attachment fails."""
    try:
        return read_terminal_until(master, marker)
    except AssertionError as failure:
        if client.poll() is None:
            raise
        assert client.stderr is not None
        raise AssertionError(f"{failure}; client stderr: {client.stderr.read()!r}") from None


@pytest.mark.parametrize(
    "fixture",
    [None, "TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"],
    ids=["cxx", "3.4", "3.7"],
)
def test_terminal_clients_exit_when_last_shell_exits(
    tmp_path_factory: pytest.TempPathFactory, fixture: str | None
) -> None:
    """Exit the last shell, close its session once, and restore each real terminal client."""
    socket = tmp_path_factory.mktemp("terminal-exit") / "socket"
    with terminal_server(socket, "cxx"), tmux_cxx.ServerConnection(str(socket)) as observer:
        session = observer.create_session(
            "exiting", "stty -echo; printf 'exit-ready\\n'; exec /bin/sh"
        )
        cursor = observer.observe_sessions().next_event
        binary = os.environ[fixture] if fixture is not None else None
        with terminal_client(str(socket), None, "exiting", stock_binary=binary) as (
            master,
            _,
            client,
        ):
            client_marker(master, client, b"exit-ready")
            os.write(master, b"exit 7\r")
            assert client.wait(timeout=0.75) == 0
            client_marker(master, client, b"[exited]")
            changes = observer.wait_session_events(cursor, 500)
            assert len(changes.records) == 1
            closed = changes.records[0].event
            assert isinstance(closed, tmux_cxx.SessionClosedEvent)
            assert closed.session == session.id and closed.name == "exiting"
            assert observer.sessions() == []
            with pytest.raises(tmux_cxx.TmuxError) as stale:
                observer.pane_status(session.pane)
            assert stale.value.code == "not_found"


@pytest.mark.parametrize("target", ["cxx", "3.4", "3.7"])
def test_cpp_terminal_client_preserves_shell_and_restores_terminal(
    tmp_path_factory: pytest.TempPathFactory, target: str
) -> None:
    """Retain shell state across detach and termination while restoring terminal ownership."""
    socket = tmp_path_factory.mktemp("terminal") / "socket"
    with terminal_server(socket, target) as (endpoint, profile, daemon):
        environment = stock_fixture_environment(endpoint[0])
        run_stock_command(
            endpoint,
            "new-session",
            "-d",
            "-s",
            "persistent",
            "stty -echo; printf 'attach-ready\\n'; exec /bin/sh",
            environment=environment,
        )
        if daemon is None:
            run_stock_command(
                endpoint, "set-option", "-g", "status", "off", environment=environment
            )
            # Keep synthetic keyboard bursts from bypassing stock prefix bindings as pasted input.
            run_stock_command(
                endpoint, "set-option", "-s", "assume-paste-time", "0", environment=environment
            )
        identities = run_stock_command(
            endpoint,
            "display-message",
            "-p",
            "-t",
            "persistent",
            "#{session_id} #{window_id} #{pane_id}",
            environment=environment,
        )
        server_pid = (
            daemon.process.pid
            if daemon is not None
            else int(
                run_stock_command(
                    endpoint, "display-message", "-p", "#{pid}", environment=environment
                )
            )
        )
        server_descriptor = os.pidfd_open(server_pid)
        shell_descriptor: int | None = None
        try:
            with terminal_client(endpoint[-1], profile, "persistent") as (master, _, client):
                client_marker(master, client, b"attach-ready")
                os.write(
                    master,
                    b"token=kept; saved_pid=$$; "
                    b'printf \'%s:%s:%s:%s\\n\' INITIAL "$token" "$saved_pid" DONE\n',
                )
                output = client_marker(master, client, b":DONE")
                match = re.search(rb"INITIAL:kept:(\d+):DONE", output)
                assert match is not None, output
                shell_descriptor = os.pidfd_open(int(match[1]))
                client.send_signal(signal.SIGCONT)
                os.write(master, b"printf '%s-%s\\n' CLIENT RESUMED\n")
                client_marker(master, client, b"CLIENT-RESUMED")
                os.write(master, b"\x02d")
                assert client.wait(timeout=0.75) == 0
                client_marker(master, client, b"[detached]")
            assert (
                run_stock_command(
                    endpoint,
                    "display-message",
                    "-p",
                    "-t",
                    "persistent",
                    "#{session_id} #{window_id} #{pane_id}",
                    environment=environment,
                )
                == identities
            )
            with terminal_client(endpoint[-1], profile, "persistent") as (master, _, client):
                client_marker(master, client, b"INITIAL:kept:")
                client.send_signal(signal.SIGTERM)
                assert client.wait(timeout=0.75) == 1
            with terminal_client(endpoint[-1], profile, "persistent") as (
                master,
                inspection,
                client,
            ):
                client_marker(master, client, b"INITIAL:kept:")
                os.write(
                    master,
                    b'test "$saved_pid" = "$$" && test "$token" = kept && '
                    b"printf '%s-%s\\n' STATE RETAINED\n",
                )
                client_marker(master, client, b"STATE-RETAINED")
                # A trapped signal interrupts read; stock may defer program resizing after redraw.
                os.write(
                    master,
                    b'trap \'printf "RESIZE:%s\\n" "$(stty size)"\' WINCH; '
                    b"printf '%s-%s\\n' RESIZE READY; IFS= read -r resize_token\n",
                )
                client_marker(master, client, b"RESIZE-READY")
                discard_terminal_output(master)
                fcntl.ioctl(inspection, termios.TIOCSWINSZ, struct.pack("HHHH", 12, 42, 0, 0))
                client.send_signal(signal.SIGWINCH)
                client_marker(master, client, b"RESIZE:12 42")
                if daemon is not None:
                    daemon.expected_exit = -signal.SIGKILL
                signal.pidfd_send_signal(server_descriptor, signal.SIGKILL)
                assert client.wait(timeout=0.75) != 0
                with selectors.DefaultSelector() as exited:
                    exited.register(shell_descriptor, selectors.EVENT_READ)
                    assert exited.select(timeout=0.75), "pane shell survived its owned server"
        finally:
            if shell_descriptor is not None:
                with suppress(ProcessLookupError):
                    signal.pidfd_send_signal(shell_descriptor, signal.SIGKILL)
                os.close(shell_descriptor)
            os.close(server_descriptor)


def test_cpp_terminal_client_restores_terminal_after_missing_target(
    tmp_path_factory: pytest.TempPathFactory,
) -> None:
    """Reject a missing target without retaining terminal modes or file flags."""
    daemon = launch_server(tmp_path_factory.mktemp("terminal") / "socket")
    try:
        with terminal_client(str(daemon.socket), None, "absent") as (_, _, client):
            _, errors = client.communicate(timeout=0.75)
            assert client.returncode != 0
            assert b"session no longer exists" in errors
    finally:
        daemon.stop()
