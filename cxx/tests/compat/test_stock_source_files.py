"""Exercise sourced files through real stock clients and the shared C++ command engine."""

import os
import subprocess
import sys
from pathlib import Path

import pytest
import tmux_cxx

from tests.compat.test_stock_clients import read_control_until
from tests.compat.test_stock_command_queues import attached_control
from tests.conftest import run_stock_command, stock_fixture_environment


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_source_file_uses_client_cwd_and_preserves_line_groups(
    server: str, tmp_path: Path, fixture: str
) -> None:
    """Use client cwd and skip only the failed file line's remaining commands."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    endpoint = [binary, "-N", "-f", "/dev/null", "-S", server]
    with tmux_cxx.ServerConnection(server) as observer:
        session = observer.create_session("line-groups", "/bin/cat")
        pane = observer.panes(session.window)[0]
    configuration = tmp_path / "client.conf"
    configuration.write_text(
        "set-buffer -b first loaded\n"
        f"paste-buffer -b absent -t %{pane.id} ; set-buffer -b skipped never\n"
        "set-buffer -b later retained\n"
    )
    completed = subprocess.run(
        [*endpoint, "source-file", configuration.name, ";", "set-buffer", "-b", "caller", "after"],
        cwd=tmp_path,
        env=environment,
        capture_output=True,
        timeout=0.9,
    )
    assert completed.returncode == 1, completed.stderr
    with tmux_cxx.ServerConnection(server) as observer:
        buffers = {buffer.name for buffer in observer.paste_buffers()}
        assert {"first", "later", "caller"} <= buffers
        assert "skipped" not in buffers


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_source_file_parse_error_defers_without_pruning_caller(
    server: str, tmp_path: Path, fixture: str
) -> None:
    """Reject every command in a malformed file while completing later caller commands once."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    endpoint = [binary, "-N", "-f", "/dev/null", "-S", server]
    configuration = tmp_path / "invalid.conf"
    configuration.write_text("set-buffer -b rejected never\nset-buffer -b missing\n")
    completed = subprocess.run(
        [*endpoint, "source-file", str(configuration), ";", "display-message", "-p", "-l", "after"],
        env=environment,
        capture_output=True,
        timeout=0.9,
    )
    assert completed.returncode == 1
    assert completed.stdout == b"after\n"
    assert b"invalid.conf:2:" in completed.stderr
    with tmux_cxx.ServerConnection(server) as observer:
        assert not any(buffer.name == "rejected" for buffer in observer.paste_buffers())


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_attached_source_file_inserts_nested_files_before_caller(
    server: str, tmp_path: Path, fixture: str
) -> None:
    """Read attached files on the server and preserve nested insertion and parse-only semantics."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    endpoint = [binary, "-N", "-f", "/dev/null", "-S", server]
    child = tmp_path / "child.conf"
    child.write_text("display-message -p -l child\n")
    parent = tmp_path / "parent.conf"
    parent.write_text(
        f"display-message -p -l before\nsource-file '{child}'\ndisplay-message -p -l after\n"
    )
    with tmux_cxx.ServerConnection(server) as observer:
        session = observer.create_session("source", "/bin/cat")
        with attached_control(endpoint, environment, f"${session.id}") as client:
            assert client.stdin is not None and client.stdout is not None
            client.stdin.write(f"source-file '{parent}' ; display-message -p -l caller\n".encode())
            client.stdin.flush()
            records = read_control_until(client.stdout.fileno(), b"caller\n%end ")
            assert b"%error " not in records
            assert records.index(b"before\n") < records.index(b"child\n")
            assert records.index(b"child\n") < records.index(b"after\n")
            assert records.index(b"after\n") < records.index(b"caller\n")
    assert (
        run_stock_command(endpoint, "source-file", "-n", str(parent), environment=environment)
        == b""
    )


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_ordinary_source_file_rejects_hidden_attachment_before_file_effects(
    server: str, tmp_path: Path, fixture: str
) -> None:
    """Reject dynamic ordinary-client attachment before earlier file commands can mutate state."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    endpoint = [binary, "-N", "-f", "/dev/null", "-S", server]
    configuration = tmp_path / "attachment.conf"
    configuration.write_text("set-buffer -b rejected before\nattach-session -t persistent\n")
    with tmux_cxx.ServerConnection(server) as observer:
        observer.create_session("persistent", "/bin/cat")
        completed = subprocess.run(
            [
                *endpoint,
                "source-file",
                str(configuration),
                ";",
                "display-message",
                "-p",
                "-l",
                "after",
            ],
            env=environment,
            capture_output=True,
            timeout=0.9,
        )
        assert completed.returncode == 1
        assert completed.stdout == b"after\n"
        assert b"ordinary source-file attachment" in completed.stderr
        assert not any(buffer.name == "rejected" for buffer in observer.paste_buffers())


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_control_source_file_reports_configuration_causes_without_error_guards(
    server: str, tmp_path: Path, fixture: str
) -> None:
    """Emit configuration records after successful source guards and continue the caller list."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    endpoint = [binary, "-N", "-f", "/dev/null", "-S", server]
    first = tmp_path / "first.conf"
    second = tmp_path / "second.conf"
    first.write_text("set-buffer -b missing\n")
    second.write_text("set-buffer -b also-missing\n")
    with tmux_cxx.ServerConnection(server) as observer:
        session = observer.create_session("causes", "/bin/cat")
        with attached_control(endpoint, environment, f"${session.id}") as client:
            assert client.stdin is not None and client.stdout is not None
            client.stdin.write(
                f"source-file '{first}' '{second}' ; display-message -p -l continued\n".encode()
            )
            client.stdin.flush()
            records = read_control_until(client.stdout.fileno(), b"continued\n%end ")
            assert b"%error " not in records
            assert records.count(b"%begin ") == 2
            assert records.count(b"%config-error ") == 2
            assert b"first.conf:1:" in records and b"second.conf:1:" in records
            client.stdin.write(b"source-file - ; display-message -p -l after-stdin\n")
            client.stdin.flush()
            rejected_stdin = read_control_until(client.stdout.fileno(), b"after-stdin\n%end ")
            assert b"Bad file descriptor" in rejected_stdin
            assert b"%config-error " not in rejected_stdin
            assert b"%error " not in rejected_stdin


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_source_file_reads_client_stdin_and_ignores_only_missing_quiet_files(
    server: str, tmp_path: Path, fixture: str
) -> None:
    """Transfer stdin through stock file messages and retain quiet missing-file completion."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    endpoint = [binary, "-N", "-f", "/dev/null", "-S", server]
    with tmux_cxx.ServerConnection(server) as observer:
        observer.create_session("first-source", "/bin/cat")
        observer.create_session("second-source", "/bin/cat")
    completed = subprocess.run(
        [*endpoint, "source-file", "-"],
        input=b"set-buffer -b stdin from-stdin\n",
        env=environment,
        capture_output=True,
        timeout=0.9,
    )
    assert completed.returncode == 0, completed.stderr
    unresolved = subprocess.run(
        [*endpoint, "source-file", "-t", "%999999", "-"],
        input=b"set-buffer -b unresolved-target retained\n",
        env=environment,
        capture_output=True,
        timeout=0.9,
    )
    assert unresolved.returncode == 0, unresolved.stderr
    assert (
        run_stock_command(
            endpoint,
            "source-file",
            "-q",
            str(tmp_path / "missing.conf"),
            environment=environment,
        )
        == b""
    )
    with tmux_cxx.ServerConnection(server) as observer:
        assert any(buffer.name == "stdin" for buffer in observer.paste_buffers())
        assert any(buffer.name == "unresolved-target" for buffer in observer.paste_buffers())


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
@pytest.mark.parametrize("unresolved_target", [False, True])
def test_blocked_server_file_keeps_other_clients_responsive(
    server: str, tmp_path: Path, fixture: str, unresolved_target: bool
) -> None:
    """A blocked local FIFO suspends only its source queue until an owned writer supplies bytes."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    endpoint = [binary, "-N", "-f", "/dev/null", "-S", server]
    fifo = tmp_path / "held.conf"
    os.mkfifo(fifo, 0o600)
    with tmux_cxx.ServerConnection(server) as observer:
        session = observer.create_session("blocked-source", "/bin/cat")
        alternate = observer.split_pane(
            session.pane, tmux_cxx.PaneSplitOrientation.LEFT_RIGHT, "/bin/cat"
        )
        if not unresolved_target:
            observer.select_pane(session.pane)
        with attached_control(endpoint, environment, f"${session.id}") as client:
            assert client.stdin is not None and client.stdout is not None
            source_target = "-t %999999 " if unresolved_target else ""
            prefix = f"select-pane -t %{session.pane} ; " if unresolved_target else ""
            client.stdin.write(
                f"{prefix}source-file {source_target}'{fifo}' ; "
                "display-message -p 'caller=#{pane_id}' ; "
                "display-message -p -l resumed\n".encode()
            )
            client.stdin.flush()
            early = read_control_until(client.stdout.fileno(), b"%end ")
            assert b"resumed\n" not in early
            observer.select_pane(alternate.id)
            assert observer.sessions()[0].name == "blocked-source"
            assert (
                run_stock_command(
                    endpoint, "display-message", "-p", "-l", "responsive", environment=environment
                )
                == b"responsive\n"
            )
            with subprocess.Popen(
                [
                    sys.executable,
                    "-c",
                    "import pathlib,sys; pathlib.Path(sys.argv[1]).write_text(sys.argv[2])",
                    str(fifo),
                    'display-message -p "file=#{pane_id}"\ndisplay-message -p -l acquired\n',
                ],
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
            ) as writer:
                try:
                    records = read_control_until(client.stdout.fileno(), b"resumed\n%end ")
                    writer.communicate(timeout=0.75)
                finally:
                    if writer.poll() is None:
                        writer.kill()
                        writer.communicate(timeout=0.15)
                assert writer.returncode == 0
            assert b"%error " not in records
            expected_pane = alternate.id if unresolved_target else session.pane
            expected_caller = session.pane if unresolved_target else alternate.id
            assert f"file=%{expected_pane}\n".encode() in records
            assert f"caller=%{expected_caller}\n".encode() in records
            assert records.index(b"acquired\n") < records.index(b"resumed\n")
            client.stdin.write(f"source-file '{fifo}' ; set-buffer -b cancelled never\n".encode())
            client.stdin.flush()
            waiting = read_control_until(client.stdout.fileno(), b"%end ")
            assert b"%error " not in waiting
        assert not any(buffer.name == "cancelled" for buffer in observer.paste_buffers())
        assert observer.sessions()[0].name == "blocked-source"
