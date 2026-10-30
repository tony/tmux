"""Exercise owned C++ server discovery, startup, and session defaults through the real CLI."""

import errno
import fcntl
import os
import re
import selectors
import signal
import socket
import stat
import struct
import subprocess
import sys
import termios
import time
from collections.abc import Generator
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager, suppress
from dataclasses import dataclass, field
from pathlib import Path

import pytest
import tmux_cxx

from tests.compat.test_cpp_terminal_client import client_marker, terminal_client
from tests.compat.test_startup_configuration import configuration_writer
from tests.conftest import fixture_environment


@dataclass
class StartupWorkspace:
    """Retain exact daemon identities discovered only through this fixture's owned socket paths."""

    root: Path
    environment: dict[str, str]
    daemons: dict[int, tuple[int, Path]] = field(default_factory=dict)

    @property
    def endpoint(self) -> Path:
        """Select the private C++ namespace independently of stock tmux environment variables."""
        return self.root / f"tmux-cxx-{os.getuid()}" / "default"

    def remember(self, endpoint: Path | None = None) -> int | None:
        """Capture a live owned daemon's stable pidfd from its socket credentials."""
        endpoint = self.endpoint if endpoint is None else endpoint
        try:
            if not stat.S_ISSOCK(endpoint.lstat().st_mode):
                return None
        except FileNotFoundError:
            return None
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as peer:
            peer.settimeout(0.75)
            try:
                peer.connect(str(endpoint))
            except OSError as error:
                if error.errno in (errno.ENOENT, errno.ECONNREFUSED):
                    return None
                raise
            pid, uid, _ = struct.unpack(
                "3i", peer.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12)
            )
        assert uid == os.getuid()
        if pid == os.getpid():
            return None
        if pid not in self.daemons:
            self.daemons[pid] = (os.pidfd_open(pid), endpoint)
        return pid

    def run(self, *arguments: str) -> subprocess.CompletedProcess[bytes]:
        """Run one bounded CLI command without a TTY and retain any daemon it leaves behind."""
        try:
            return subprocess.run(
                [os.environ["TMUX_CXX_DAEMON"], *arguments],
                stdin=subprocess.DEVNULL,
                capture_output=True,
                env=self.environment,
                timeout=0.9,
            )
        finally:
            self.remember()

    def stop(self) -> None:
        """Retire only remembered daemons and require their owned socket paths to disappear."""
        self.remember()
        endpoints = {endpoint for _, endpoint in self.daemons.values()}
        try:
            with selectors.DefaultSelector() as exited:
                for descriptor, _ in self.daemons.values():
                    with suppress(ProcessLookupError):
                        signal.pidfd_send_signal(descriptor, signal.SIGTERM)
                    exited.register(descriptor, selectors.EVENT_READ)
                deadline = time.monotonic() + 0.85
                while exited.get_map():
                    ready = exited.select(timeout=max(0, deadline - time.monotonic()))
                    assert ready, "owned launched daemon exceeded its shutdown bound"
                    for key, _ in ready:
                        exited.unregister(key.fd)
            for endpoint in endpoints:
                assert not endpoint.exists(), "owned daemon retained its stock socket"
                assert not Path(str(endpoint) + ".native").exists()
        finally:
            for descriptor, _ in self.daemons.values():
                with suppress(ProcessLookupError):
                    signal.pidfd_send_signal(descriptor, signal.SIGKILL)
                os.close(descriptor)
            self.daemons.clear()


@pytest.fixture
def startup_workspace(tmp_path_factory: pytest.TempPathFactory) -> Generator[StartupWorkspace]:
    """Isolate automatic startup from every real user server and clean up reparented daemons."""
    root = tmp_path_factory.mktemp("s")
    environment = fixture_environment()
    environment["TERM"] = "xterm-256color"
    environment["TMUX_CXX_TMPDIR"] = str(root)
    stock = root / "stock-unused"
    stock.mkdir()
    (stock / "socket").write_bytes(b"stock namespace sentinel")
    environment["TMUX_TMPDIR"] = str(stock)
    environment["TMUX"] = f"{stock / 'socket'},1,0"
    workspace = StartupWorkspace(root, environment)
    try:
        yield workspace
    finally:
        workspace.stop()


@contextmanager
def startup_terminal(
    workspace: StartupWorkspace, *arguments: str
) -> Generator[tuple[int, subprocess.Popen[bytes]]]:
    """Run arbitrary startup arguments on an owned PTY and verify complete terminal restoration."""
    master, slave = os.openpty()
    inspection = os.dup(slave)
    try:
        fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 8, 60, 0, 0))
        original_mode = termios.tcgetattr(inspection)
        original_flags = fcntl.fcntl(inspection, fcntl.F_GETFL)
        with subprocess.Popen(
            [os.environ["TMUX_CXX_DAEMON"], *arguments],
            stdin=slave,
            stdout=slave,
            stderr=subprocess.PIPE,
            env=workspace.environment,
        ) as client:
            os.close(slave)
            slave = -1
            try:
                yield master, client
            finally:
                if client.poll() is None:
                    client.kill()
                    client.communicate(timeout=0.15)
                else:
                    assert termios.tcgetattr(inspection) == original_mode
                    assert fcntl.fcntl(inspection, fcntl.F_GETFL) == original_flags
                workspace.remember()
    finally:
        if slave >= 0:
            os.close(slave)
        os.close(master)
        os.close(inspection)


def test_bare_startup_and_new_keep_numeric_sessions_on_one_server(
    startup_workspace: StartupWorkspace,
) -> None:
    """Retain distinct numeric sessions and their shells in the private default namespace."""
    workspace = startup_workspace
    with startup_terminal(workspace) as (master, client):
        os.write(master, b"preserved=bare; printf '%s-%s\\n' BARE READY\n")
        client_marker(master, client, b"BARE-READY")
        assert workspace.remember() is not None
        with tmux_cxx.ServerConnection(str(workspace.endpoint)) as observer:
            sessions = observer.sessions()
            assert [session.name for session in sessions] == ["0"]
            original_pane = sessions[0].pane
            instance = observer.observed_server_instance()
        os.write(master, b"\x02d")
        assert client.wait(timeout=0.75) == 0
        client_marker(master, client, b"[detached]")
    with startup_terminal(workspace, "new") as (master, client):
        os.write(master, b"printf '%s-%s\\n' NEXT READY\n")
        client_marker(master, client, b"NEXT-READY")
        with tmux_cxx.ServerConnection(str(workspace.endpoint)) as observer:
            sessions = observer.sessions()
            assert [session.name for session in sessions] == ["0", "1"]
            assert sessions[0].pane == original_pane
            assert observer.observed_server_instance() == instance
        os.write(master, b"\x02d")
        assert client.wait(timeout=0.75) == 0
    with terminal_client(str(workspace.endpoint), None, "0") as (master, _, client):
        os.write(master, b"test \"$preserved\" = bare && printf '%s-%s\\n' BARE RETAINED\n")
        client_marker(master, client, b"BARE-RETAINED")
        os.write(master, b"\x02d")
        assert client.wait(timeout=0.75) == 0
    assert (workspace.root / "stock-unused/socket").read_bytes() == b"stock namespace sentinel"


def test_attached_creation_retains_original_hook_arguments(
    startup_workspace: StartupWorkspace,
) -> None:
    """Keep repeated names and omitted operands visible to hooks through real terminal startup."""
    workspace = startup_workspace
    seeded = workspace.run("new-session", "-d", "-sseed", "/bin/cat")
    assert seeded.returncode == 0, seeded.stderr
    with tmux_cxx.ServerConnection(str(workspace.endpoint)) as observer:
        seed_window = observer.sessions()[0].window
        observer.set_hook(
            tmux_cxx.GlobalSessionHooks(),
            "after-new-session",
            "rename-window -t seed:0 '#{hook_flag_d}|#{hook_flag_s_0}|#{hook_flag_s_1}|"
            "#{hook_argument_0}'; wait-for -S cli-created",
        )
        for arguments, expected in (
            (("new", "-signored", "-sattached", "/bin/sh"), "|ignored|attached|/bin/sh"),
            ((), "|||"),
        ):
            before = {session.id for session in observer.sessions()}
            with startup_terminal(workspace, *arguments) as (master, client):
                observer.wait_for_signal("cli-created", 500)
                created = [session for session in observer.sessions() if session.id not in before]
                assert len(created) == 1
                session = created[0]
                assert observer.window(seed_window).name == expected
                assert [client.session for client in observer.clients() if client.identified] == [
                    session.id
                ]
                os.write(master, b"stty -echo; printf '%s-%s\\n' CLI READY\n")
                client_marker(master, client, b"CLI-READY")
                os.write(master, b"\x02d")
                assert client.wait(timeout=0.75) == 0
            assert session.id in {current.id for current in observer.sessions()}


def test_last_shell_exit_retires_launched_daemon_after_final_connection(
    startup_workspace: StartupWorkspace,
) -> None:
    """Restore the terminal and finish a suspended closing hook before the empty daemon retires."""
    workspace = startup_workspace
    configuration = workspace.root / "closing.conf"
    os.mkfifo(configuration, 0o600)
    with startup_terminal(workspace) as (master, client):
        os.write(master, b"stty -echo; printf '%s-%s\\n' EMPTY READY\n")
        client_marker(master, client, b"EMPTY-READY")
        daemon_pid = workspace.remember()
        assert daemon_pid is not None
        descriptor, endpoint = workspace.daemons[daemon_pid]
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as final_observer:
            final_observer.settimeout(0.75)
            final_observer.connect(str(endpoint) + ".native")
            with tmux_cxx.ServerConnection(str(endpoint)) as observer:
                sessions = observer.sessions()
                assert len(sessions) == 1 and sessions[0].name == "0"
                session = sessions[0]
                observer.set_hook(
                    tmux_cxx.GlobalSessionHooks(),
                    "session-closed",
                    f"source-file '{configuration}'; "
                    "set-buffer -b closing-effect finished; wait-for -S closing-finished",
                )
                cursor = observer.observe_sessions().next_event
                os.write(master, b"exit 7\r")
                assert client.wait(timeout=0.75) == 0
                client_marker(master, client, b"[exited]")
                changes = observer.wait_session_events(cursor, 500)
                assert len(changes.records) == 1
                closed = changes.records[0].event
                assert isinstance(closed, tmux_cxx.SessionClosedEvent)
                assert closed.session == session.id and closed.name == "0"
                assert observer.sessions() == []
            with configuration_writer(configuration) as writer:
                # Peer EOF proves the daemon disposed the final connection before reconnection.
                final_observer.shutdown(socket.SHUT_WR)
                assert final_observer.recv(1) == b""
                with (
                    tmux_cxx.ServerConnection(str(endpoint)) as releaser,
                    socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as completion_observer,
                ):
                    assert releaser.sessions() == []
                    completion_observer.connect(str(endpoint) + ".native")
                    writer.communicate(input=b"set-buffer -b closing-source loaded\n", timeout=0.75)
                    assert writer.returncode == 0
                    releaser.wait_for_signal("closing-finished", 500)
                    assert releaser.read_paste_buffer("closing-source") == b"loaded"
                    assert releaser.read_paste_buffer("closing-effect") == b"finished"
        with selectors.DefaultSelector() as exited:
            exited.register(descriptor, selectors.EVENT_READ)
            assert exited.select(timeout=0.75), "empty launched daemon did not retire"
        assert not endpoint.exists()
        assert not Path(str(endpoint) + ".native").exists()


def test_detached_new_and_rejected_admission_preserve_server_state(
    startup_workspace: StartupWorkspace,
) -> None:
    """Reject invalid admission before startup while allowing detached creation without a TTY."""
    workspace = startup_workspace
    invalid = workspace.run("new-session", "-s")
    assert invalid.returncode != 0 and b"-s" in invalid.stderr
    assert not workspace.endpoint.exists()
    rejected = workspace.run("new-session", "-s", "rejected", "/bin/sh")
    assert rejected.returncode != 0 and b"terminal" in rejected.stderr.lower()
    assert not workspace.endpoint.exists()
    workspace.endpoint.parent.mkdir(mode=0o700)
    created = workspace.run(
        "--socket",
        str(workspace.endpoint),
        "--profile",
        "imsg-16-linux-x86_64",
        "new-session",
        "-d",
        "-s",
        "detached",
        "/bin/sh",
    )
    assert (created.returncode, created.stdout, created.stderr) == (0, b"", b"")
    with tmux_cxx.ServerConnection(str(workspace.endpoint)) as observer:
        before = [(session.id, session.name, session.pane) for session in observer.sessions()]
        instance = observer.observed_server_instance()
    duplicate = workspace.run("new", "-d", "-s", "detached", "/bin/sh")
    assert duplicate.returncode != 0 and b"already exists" in duplicate.stderr
    rejected = workspace.run("new-session", "-s", "rejected", "/bin/sh")
    assert rejected.returncode != 0 and b"terminal" in rejected.stderr.lower()
    with tmux_cxx.ServerConnection(str(workspace.endpoint)) as observer:
        assert [
            (session.id, session.name, session.pane) for session in observer.sessions()
        ] == before
        assert observer.observed_server_instance() == instance


def test_simultaneous_starters_share_one_committed_daemon(
    startup_workspace: StartupWorkspace,
) -> None:
    """Release two real CLI processes together and retain both sessions on one server instance."""
    workspace = startup_workspace
    ready_read, ready_write = os.pipe()
    gate_read, gate_write = os.pipe()
    children: list[subprocess.Popen[bytes]] = []
    script = (
        "import os,sys\n"
        "ready=int(sys.argv[1]); gate=int(sys.argv[2])\n"
        "os.write(ready,b'R')\n"
        "assert os.read(gate,1)==b'G'\n"
        "os.close(ready); os.close(gate)\n"
        "os.execv(sys.argv[3],sys.argv[3:])\n"
    )
    try:
        for name in ("first", "second"):
            children.append(
                subprocess.Popen(
                    [
                        sys.executable,
                        "-c",
                        script,
                        str(ready_write),
                        str(gate_read),
                        os.environ["TMUX_CXX_DAEMON"],
                        "new-session",
                        "-d",
                        "-s",
                        name,
                        "/bin/sh",
                    ],
                    stdin=subprocess.DEVNULL,
                    stdout=subprocess.PIPE,
                    stderr=subprocess.PIPE,
                    pass_fds=(ready_write, gate_read),
                    env=workspace.environment,
                )
            )
        os.close(ready_write)
        ready_write = -1
        os.close(gate_read)
        gate_read = -1
        markers = bytearray()
        with selectors.DefaultSelector() as ready:
            ready.register(ready_read, selectors.EVENT_READ)
            deadline = time.monotonic() + 0.75
            while len(markers) < 2:
                assert ready.select(timeout=max(0, deadline - time.monotonic()))
                fragment = os.read(ready_read, 2 - len(markers))
                assert fragment, "starter exited before its launch gate"
                markers.extend(fragment)
        assert markers == b"RR"
        os.write(gate_write, b"GG")
        for child in children:
            output, errors = child.communicate(timeout=0.9)
            workspace.remember()
            assert (child.returncode, output, errors) == (0, b"", b"")
        with tmux_cxx.ServerConnection(str(workspace.endpoint)) as observer:
            assert {session.name for session in observer.sessions()} == {"first", "second"}
            assert observer.observed_server_instance()
        assert len(workspace.daemons) == 1
    finally:
        for child in children:
            if child.poll() is None:
                child.kill()
            child.communicate(timeout=0.15)
        for descriptor in (ready_read, ready_write, gate_read, gate_write):
            if descriptor >= 0:
                os.close(descriptor)


def test_stale_owned_sockets_restart_without_replacing_unsafe_paths(
    startup_workspace: StartupWorkspace,
) -> None:
    """Replace stale owned sockets while preserving regular files and symlink identities."""
    workspace = startup_workspace
    created = workspace.run("new-session", "-d", "-s", "old", "/bin/sh")
    assert created.returncode == 0, created.stderr
    old_pid = workspace.remember()
    assert old_pid is not None
    with tmux_cxx.ServerConnection(str(workspace.endpoint)) as observer:
        observer.sessions()
        old_instance = observer.observed_server_instance()
    descriptor, _ = workspace.daemons[old_pid]
    signal.pidfd_send_signal(descriptor, signal.SIGKILL)
    with selectors.DefaultSelector() as exited:
        exited.register(descriptor, selectors.EVENT_READ)
        assert exited.select(timeout=0.75)
    os.close(descriptor)
    del workspace.daemons[old_pid]
    assert workspace.endpoint.is_socket()
    created = workspace.run("new", "-d", "-s", "replacement", "/bin/sh")
    assert created.returncode == 0, created.stderr
    assert workspace.remember() != old_pid
    with tmux_cxx.ServerConnection(str(workspace.endpoint)) as observer:
        assert [session.name for session in observer.sessions()] == ["replacement"]
        assert observer.observed_server_instance() != old_instance
    workspace.stop()
    workspace.endpoint.write_bytes(b"preserve regular socket-path file")
    original = workspace.endpoint.lstat()
    rejected = workspace.run("new-session", "-d", "-s", "unsafe")
    assert rejected.returncode != 0 and rejected.stderr
    assert workspace.endpoint.lstat().st_ino == original.st_ino
    assert workspace.endpoint.read_bytes() == b"preserve regular socket-path file"
    workspace.endpoint.unlink()
    sentinel = workspace.root / "symlink-target"
    sentinel.write_bytes(b"preserve symlink target")
    workspace.endpoint.symlink_to(sentinel)
    original = workspace.endpoint.lstat()
    rejected = workspace.run("new", "-d", "-s", "unsafe")
    assert rejected.returncode != 0 and rejected.stderr
    assert workspace.endpoint.is_symlink()
    assert workspace.endpoint.lstat().st_ino == original.st_ino
    assert sentinel.read_bytes() == b"preserve symlink target"


def test_foreground_serve_rejects_held_startup_lock_before_binding(
    startup_workspace: StartupWorkspace,
) -> None:
    """Keep manual serving from binding while an owned launcher holds the endpoint lock."""
    workspace = startup_workspace
    workspace.endpoint.parent.mkdir(mode=0o700)
    lock_path = Path(str(workspace.endpoint) + ".lock")
    lock = os.open(lock_path, os.O_RDWR | os.O_CREAT | os.O_CLOEXEC, 0o600)
    read_fd, write_fd = os.pipe()
    try:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        identity = lock_path.stat().st_ino
        with subprocess.Popen(
            [
                os.environ["TMUX_CXX_DAEMON"],
                "serve",
                "--socket",
                str(workspace.endpoint),
                "--ready-fd",
                str(write_fd),
            ],
            stdin=subprocess.DEVNULL,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            pass_fds=(write_fd,),
            env=workspace.environment,
        ) as daemon:
            os.close(write_fd)
            write_fd = -1
            try:
                with selectors.DefaultSelector() as ready:
                    ready.register(read_fd, selectors.EVENT_READ)
                    assert ready.select(timeout=0.75), "manual serve did not resolve its lock"
                    readiness = os.read(read_fd, 1)
                if readiness == b"R":
                    daemon.terminate()
                _, errors = daemon.communicate(timeout=0.75)
            finally:
                if daemon.poll() is None:
                    daemon.kill()
                    daemon.communicate(timeout=0.15)
            assert readiness == b"", "manual serve bound an endpoint despite the held startup lock"
            assert daemon.returncode != 0 and b"lock" in errors.lower()
        assert not workspace.endpoint.exists()
        assert not Path(str(workspace.endpoint) + ".native").exists()
        assert lock_path.stat().st_ino == identity
    finally:
        os.close(lock)
        os.close(read_fd)
        if write_fd >= 0:
            os.close(write_fd)


def test_launched_daemon_does_not_depend_on_attached_client_reaping(
    startup_workspace: StartupWorkspace,
) -> None:
    """Keep daemon lifetime independent of a stopped original client after committed startup."""
    workspace = startup_workspace
    with startup_terminal(workspace) as (master, client):
        os.write(master, b"printf '%s:%s:%s\\n' DAEMON \"$$\" READY\n")
        output = client_marker(master, client, b":READY")
        match = re.search(rb"DAEMON:(\d+):READY", output)
        assert match is not None, output
        shell_descriptor = os.pidfd_open(int(match[1]))
        daemon_pid = workspace.remember()
        assert daemon_pid is not None
        descriptor, endpoint = workspace.daemons[daemon_pid]
        status_path = Path(f"/proc/{daemon_pid}/status")
        before = status_path.read_text()
        killed = False
        try:
            with ThreadPoolExecutor(max_workers=1) as events:
                stopped = events.submit(os.waitid, os.P_PID, client.pid, os.WSTOPPED | os.WNOWAIT)
                try:
                    client.send_signal(signal.SIGSTOP)
                    event = stopped.result(timeout=0.75)
                    assert event is not None and event.si_code == os.CLD_STOPPED
                    signal.pidfd_send_signal(descriptor, signal.SIGKILL)
                    killed = True
                    with selectors.DefaultSelector() as exited:
                        exited.register(descriptor, selectors.EVENT_READ)
                        assert exited.select(timeout=0.75)
                    try:
                        after = "; ".join(
                            line
                            for line in status_path.read_text().splitlines()
                            if line.startswith(("State:", "PPid:"))
                        )
                    except (FileNotFoundError, ProcessLookupError):
                        after = "daemon already reaped"
                finally:
                    client.send_signal(signal.SIGCONT)
            assert client.wait(timeout=0.75) != 0
            with selectors.DefaultSelector() as exited:
                exited.register(shell_descriptor, selectors.EVENT_READ)
                assert exited.select(timeout=0.75), "pane shell survived its owned server"
            parent = next(line for line in before.splitlines() if line.startswith("PPid:"))
            assert parent.split()[1] != str(client.pid), (
                f"daemon still depended on attached client {client.pid}; before: {parent}; "
                f"after SIGKILL: {after}"
            )
        finally:
            with suppress(ProcessLookupError):
                signal.pidfd_send_signal(shell_descriptor, signal.SIGKILL)
            os.close(shell_descriptor)
            if killed:
                os.close(descriptor)
                del workspace.daemons[daemon_pid]
                endpoint.unlink(missing_ok=True)
                Path(str(endpoint) + ".native").unlink(missing_ok=True)


def test_default_attach_uses_activity_instead_of_creation_order(
    startup_workspace: StartupWorkspace,
) -> None:
    """Prefer recent attachment activity over session creation order after all clients detach."""
    workspace = startup_workspace
    for name in ("older", "newer"):
        created = workspace.run(
            "new-session", "-d", "-s", name, f"printf 'session-{name}\\n'; exec /bin/cat"
        )
        assert created.returncode == 0, created.stderr
    with startup_terminal(workspace, "attach-session") as (master, client):
        client_marker(master, client, b"session-newer")
        os.write(master, b"\x02d")
        assert client.wait(timeout=0.75) == 0
    with terminal_client(str(workspace.endpoint), None, "older") as (master, _, client):
        client_marker(master, client, b"session-older")
        os.write(master, b"\x02d")
        assert client.wait(timeout=0.75) == 0
    with startup_terminal(workspace, "attach") as (master, client):
        client_marker(master, client, b"session-older")
        with tmux_cxx.ServerConnection(str(workspace.endpoint)) as observer:
            older = next(session for session in observer.sessions() if session.name == "older")
            assert [client.session for client in observer.clients() if client.identified] == [
                older.id
            ]
        os.write(master, b"\x02d")
        assert client.wait(timeout=0.75) == 0


def reject_live_protocol(listener: socket.socket) -> None:
    """Return malformed stock framing while preserving the live listener's identity."""
    peer, _ = listener.accept()
    with peer:
        peer.settimeout(0.75)
        assert peer.recv(65536)
        peer.sendall(bytes(16))
        peer.shutdown(socket.SHUT_WR)
        while peer.recv(65536):
            pass


def test_connect_only_and_live_protocol_errors_never_start_servers(
    startup_workspace: StartupWorkspace,
) -> None:
    """Keep no-start and native actions connect-only, including errors from a live endpoint."""
    workspace = startup_workspace
    for arguments in (
        ("-N", "new-session", "-d"),
        ("--no-start-server", "new", "-d"),
        ("list",),
        ("create", "native", "/bin/sh"),
    ):
        result = workspace.run("--socket", str(workspace.endpoint), *arguments)
        assert result.returncode != 0
        assert b"connect" in result.stderr.lower() or b"no server" in result.stderr.lower()
        assert not workspace.endpoint.exists()
        assert not Path(str(workspace.endpoint) + ".native").exists()
    with (
        pytest.raises(tmux_cxx.TmuxError, match="connect"),
        tmux_cxx.ServerConnection(str(workspace.endpoint)) as observer,
    ):
        observer.sessions()
    live = workspace.root / "live"
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as listener:
        listener.bind(str(live))
        listener.listen()
        listener.settimeout(0.75)
        original = live.lstat()
        with ThreadPoolExecutor(max_workers=1) as worker:
            rejected = worker.submit(reject_live_protocol, listener)
            result = workspace.run("--socket", str(live), "new-session", "-d", "-s", "rejected")
            workspace.remember(live)
            rejected.result(timeout=0.85)
        assert result.returncode != 0
        assert b"invalid stock frame length" in result.stderr.lower()
        assert live.lstat().st_ino == original.st_ino
        assert not Path(str(live) + ".native").exists()
