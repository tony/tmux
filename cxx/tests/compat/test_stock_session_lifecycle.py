"""Exercise exact stock session targets, linked programs, and attached-client cleanup."""

import fcntl
import os
import shlex
import struct
import subprocess
import termios
from pathlib import Path

import pytest
import tmux_cxx

from tests.compat.test_stock_clients import (
    read_control_block,
    read_control_until,
    read_terminal_until,
)
from tests.conftest import stock_fixture_environment


# Dozens of real stock-client processes make this reference matrix an outer-loop test.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_stock_session_targets_preserve_linked_programs(server: str, fixture: str) -> None:
    """Exact queries and destruction preserve unrelated sessions and shared live pane programs."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    client = [binary, "-N", "-f", "/dev/null", "-S", server]
    reference_socket = Path(server).with_name("lifecycle-ref")
    reference = [binary, "-f", "/dev/null", "-S", str(reference_socket)]
    reference_output = Path(server).with_name("lifecycle-pty")
    assert not reference_socket.exists() and not reference_output.exists()
    output: int | None = None

    def run(endpoint: list[str], *arguments: str) -> subprocess.CompletedProcess[bytes]:
        """Run one bounded stock command on its owned endpoint without hiding its exit status."""
        return subprocess.run(
            [*endpoint, *arguments], env=environment, capture_output=True, timeout=0.9
        )

    with tmux_cxx.ServerConnection(server) as observer:
        source = observer.create_session(
            "lifecycle-source", "stty -echo; printf 'native-lifecycle-ready\\n'; exec /bin/cat"
        )
        other = observer.create_session("lifecycle-survivor", "/bin/cat")
        extra = observer.create_session("lifecycle-extra", "/bin/cat")
        shared = observer.link_window(source.window, other.id, 4)
        observer.select_window(shared.id)
        observer.wait_pane_output(source.pane, b"native-lifecycle-ready", 500)
        try:
            os.mkfifo(reference_output)
            output = os.open(reference_output, os.O_RDWR | os.O_NONBLOCK)
            for name in (source.name, other.name, extra.name):
                command = "/bin/cat"
                if name == source.name:
                    command = (
                        "stty -echo; printf 'reference-lifecycle-ready\\n' > "
                        f"{shlex.quote(str(reference_output))}; exec /bin/cat"
                    )
                created = run(reference, "new-session", "-d", "-s", name, command)
                assert created.returncode == 0, created.stderr
            read_terminal_until(output, b"reference-lifecycle-ready")
            assert (
                run(
                    reference,
                    "link-window",
                    "-s",
                    "lifecycle-source:0",
                    "-t",
                    "lifecycle-survivor:4",
                ).returncode
                == 0
            )
            assert run(reference, "select-window", "-t", "lifecycle-survivor:4").returncode == 0
            identities = run(
                reference,
                "display-message",
                "-p",
                "-t",
                "lifecycle-source",
                "#{session_id} #{pane_id}",
            )
            assert identities.returncode == 0
            reference_session, reference_pane = identities.stdout.decode().split()
            assert (
                run(
                    reference,
                    "pipe-pane",
                    "-t",
                    reference_pane,
                    "cat > " + shlex.quote(str(reference_output)),
                ).returncode
                == 0
            )

            shadow = observer.create_session("$999999", "/bin/cat")
            assert shadow.id != 999999
            reference_shadow = run(
                reference,
                "new-session",
                "-d",
                "-P",
                "-F",
                "#{session_id}",
                "-s",
                "$999999",
                "/bin/cat",
            )
            assert reference_shadow.returncode == 0, reference_shadow.stderr
            reference_shadow_id = reference_shadow.stdout.decode().strip()
            assert reference_shadow_id.startswith("$") and reference_shadow_id != "$999999"
            for endpoint, identity in ((reference, reference_shadow_id), (client, f"${shadow.id}")):
                missing_id = run(endpoint, "has-session", "-t", "$999999")
                assert missing_id.returncode != 0 and missing_id.stderr
                assert missing_id.stdout == b""
                assert run(endpoint, "kill-session", "-t", identity).returncode == 0

            before = [
                (session.id, session.name, session.revision) for session in observer.sessions()
            ]
            for endpoint, identity in ((reference, reference_session), (client, f"${source.id}")):
                for name in ("has-session", "has"):
                    for target in (source.name, identity, "$0" + identity[1:]):
                        found = run(endpoint, name, "-t", target)
                        assert found.returncode == 0, found.stderr
                        assert found.stdout == found.stderr == b""
                    for target in ("lifecycle-missing", "$999999"):
                        missing = run(endpoint, name, "-t", target)
                        assert missing.returncode != 0 and missing.stderr
                        assert missing.stdout == b""
            assert [(s.id, s.name, s.revision) for s in observer.sessions()] == before
            for arguments in (
                ("kill-session", "-t", "lifecycle-missing"),
                ("kill-session", "-t", "$999999"),
                ("kill-session", "-a", "-t", source.name),
                ("kill-session", "-C", "-t", source.name),
                ("kill-session", "-g", "-t", source.name),
                ("kill-session",),
                ("kill-session", "-t", source.name, "extra"),
                ("kill", "-t", source.name),
                ("has-session", "-a", "-t", source.name),
                ("has-session", "-C", "-t", source.name),
                ("has-session", "-g", "-t", source.name),
                ("has-session",),
                ("has", "-t", source.name, "extra"),
            ):
                rejected = run(client, *arguments)
                assert rejected.returncode != 0 and rejected.stderr
                assert [(s.id, s.name, s.revision) for s in observer.sessions()] == before
                assert observer.window(source.window).pane == source.pane
                assert [link.index for link in observer.window_links(other.id)] == [0, 4]

            for endpoint, identity in ((client, f"${source.id}"), (reference, reference_session)):
                removed_extra = run(endpoint, "kill-session", "-t", extra.name)
                assert removed_extra.returncode == 0, removed_extra.stderr
                assert removed_extra.stdout == removed_extra.stderr == b""
                removed_source = run(endpoint, "kill-session", "-t", identity)
                assert removed_source.returncode == 0, removed_source.stderr
                assert removed_source.stdout == removed_source.stderr == b""
                assert run(endpoint, "has-session", "-t", identity).returncode != 0
                assert run(endpoint, "has", "-t", other.name).returncode == 0
            assert [s.id for s in observer.sessions()] == [other.id]
            assert observer.window(source.window).pane == source.pane
            assert [link.index for link in observer.window_links(other.id)] == [0, 4]
            observer.send_pane_input(source.pane, b"native-shared-cat-survives\n")
            assert b"native-shared-cat-survives\r\n" in observer.wait_pane_output(
                source.pane, b"native-shared-cat-survives\r\n", 500
            )
            assert (
                run(
                    reference,
                    "send-keys",
                    "-t",
                    reference_pane,
                    "-l",
                    "reference-shared-cat-survives",
                ).returncode
                == 0
            )
            assert run(reference, "send-keys", "-t", reference_pane, "Enter").returncode == 0
            assert b"reference-shared-cat-survives\r\n" in read_terminal_until(
                output, b"reference-shared-cat-survives\r\n"
            )
        finally:
            try:
                if reference_socket.exists():
                    subprocess.run(
                        [*reference, "kill-server"],
                        env=environment,
                        capture_output=True,
                        timeout=0.9,
                    )
            finally:
                if output is not None:
                    os.close(output)
                reference_output.unlink(missing_ok=True)
                reference_socket.unlink(missing_ok=True)


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_stock_kill_session_restores_attached_terminal(server: str, fixture: str) -> None:
    """Destroying an attached session exits its ordinary client and restores the owned terminal."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    base = [binary, "-N", "-f", "/dev/null", "-S", server]
    with tmux_cxx.ServerConnection(server) as observer:
        session = observer.create_session(
            "lifecycle-attached", "printf 'lifecycle-attached-ready\\n'; exec /bin/cat"
        )
        observer.wait_pane_output(session.pane, b"lifecycle-attached-ready", 500)
        master, slave = os.openpty()
        fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 8, 40, 0, 0))
        inspection = os.dup(slave)
        original = termios.tcgetattr(inspection)
        client = subprocess.Popen(
            [*base, "attach-session", "-t", session.name],
            stdin=slave,
            stdout=slave,
            stderr=subprocess.PIPE,
            env=environment,
        )
        os.close(slave)
        assert client.stderr is not None
        try:
            rendered = read_terminal_until(master, b"lifecycle-attached-ready")
            assert b"\x1b[?1049h" in rendered
            assert len(observer.clients()) == 1
            assert observer.clients()[0].session == session.id
            removed = subprocess.run(
                [*base, "kill-session", "-t", session.name],
                env=environment,
                capture_output=True,
                timeout=0.9,
            )
            assert removed.returncode == 0, removed.stderr
            assert removed.stdout == removed.stderr == b""
            assert b"\x1b[?1049l" in read_terminal_until(master, b"\x1b[?1049l")
            assert client.wait(timeout=0.7) == 0, client.stderr.read()
            assert termios.tcgetattr(inspection) == original
            assert observer.clients() == [] and observer.sessions() == []
        finally:
            if client.poll() is None:
                client.kill()
                client.wait(timeout=0.15)
            client.stderr.close()
            os.close(master)
            os.close(inspection)


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_stock_control_self_kill_retains_declared_command_channel(
    server: str, fixture: str
) -> None:
    """Control self-kill preserves guarded commands under its declared quirk until explicit exit."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    with tmux_cxx.ServerConnection(server) as observer:
        session = observer.create_session("lifecycle-control", "/bin/cat")
        survivor = observer.create_session("lifecycle-control-survivor", "/bin/cat")
        client = subprocess.Popen(
            [
                binary,
                "-N",
                "-f",
                "/dev/null",
                "-S",
                server,
                "-C",
                "attach-session",
                "-t",
                session.name,
            ],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            env=environment,
        )
        assert client.stdin is not None and client.stdout is not None and client.stderr is not None
        try:
            attached = read_control_until(
                client.stdout.fileno(), f"%session-changed ${session.id} {session.name}".encode()
            )
            assert b"%end " in attached and b"%error " not in attached
            connected = observer.clients()
            assert len(connected) == 1 and connected[0].session == session.id
            compatibility = observer.stock_client_compatibility(connected[0].id)
            assert "unattached_control_channel_stays_open" in compatibility.quirks
            assert {"has-session", "has", "kill-session"} <= set(compatibility.commands)
            client.stdin.write(f"kill-session -t ${session.id}\n".encode())
            client.stdin.flush()
            removed = read_control_block(client.stdout.fileno())
            assert b"%end " in removed and b"%error " not in removed
            if b"%sessions-changed\n" not in removed:
                removed += read_control_until(client.stdout.fileno(), b"%sessions-changed\n")
            begins = [line for line in removed.splitlines() if line.startswith(b"%begin ")]
            ends = [line for line in removed.splitlines() if line.startswith(b"%end ")]
            assert len(begins) == len(ends) == 1 and begins[0].split()[1:] == ends[0].split()[1:]
            assert removed.index(b"%end ") < removed.index(b"%sessions-changed\n")
            detached = observer.clients()
            assert len(detached) == 1 and detached[0].id == connected[0].id
            assert detached[0].session is None and detached[0].detached_from == session.name
            assert [value.id for value in observer.sessions()] == [survivor.id]
            assert client.poll() is None
            client.stdin.write(f"has-session -t ${session.id}\n".encode())
            client.stdin.flush()
            missing = read_control_block(client.stdout.fileno())
            assert b"%error " in missing
            client.stdin.write(b"list-sessions -F '#{session_name}'\n")
            client.stdin.flush()
            retained = read_control_block(client.stdout.fileno())
            assert b"%end " in retained and b"%error " not in retained
            assert survivor.name.encode() in retained
            client.stdin.write(b"\n")
            client.stdin.flush()
            assert client.wait(timeout=0.7) == 0, client.stderr.read()
            assert observer.clients() == []
            assert [value.id for value in observer.sessions()] == [survivor.id]
        finally:
            if client.poll() is None:
                client.kill()
                client.wait(timeout=0.15)
            client.stdin.close()
            client.stdout.close()
            client.stderr.close()
