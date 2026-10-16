"""Drive the C++ command prompt through owned C++ and stock terminal clients."""

import os
import subprocess
import sys
from pathlib import Path

import pytest
import tmux_cxx

from tests.compat.test_cpp_terminal_client import client_marker, terminal_client
from tests.compat.test_stock_clients import discard_terminal_output
from tests.conftest import stock_fixture_environment


@pytest.mark.parametrize(
    "fixture",
    [None, "TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"],
    ids=["cxx", "3.4", "3.7"],
)
@pytest.mark.parametrize("departure", ["session-exit", "pane-exit", "detach", "submitted-exit"])
def test_prompt_departure_preserves_exit_handshake(
    server: str, fixture: str | None, departure: str
) -> None:
    """Restore terminals and cancel queued commands when prompt attachment ends."""
    with tmux_cxx.ServerConnection(server) as observer:
        session = observer.create_session(
            "closing", "stty -echo; printf 'closing-ready\\n'; exec /bin/sh"
        )
        binary = os.environ[fixture] if fixture is not None else None
        with terminal_client(server, None, "closing", stock_binary=binary) as (master, _, client):
            client_marker(master, client, b"closing-ready")
            discard_terminal_output(master)
            os.write(master, b"\x02:")
            client_marker(master, client, b":")
            if departure == "session-exit":
                observer.kill_session(session.id)
            elif departure == "pane-exit":
                observer.send_pane_input(session.pane, b"exit\r")
            elif departure == "detach":
                observer.detach_client(observer.clients()[0].id)
            else:
                os.write(
                    master,
                    b"kill-session -t closing; set-buffer -b after-departure unexpected; "
                    b"display-message -p after\r",
                )
            assert client.wait(timeout=0.75) == 0
            marker = b"[detached" if departure == "detach" else b"[exited]"
            client_marker(master, client, marker)
            assert bool(observer.sessions()) == (departure == "detach")
            assert not any(buffer.name == "after-departure" for buffer in observer.paste_buffers())


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_startup_prompt_departure_cancels_its_caller(server: str, fixture: str) -> None:
    """Cancel a startup group's waiting prompt through the normal exit handshake."""
    with tmux_cxx.ServerConnection(server) as observer:
        session = observer.create_session("startup-prompt", "/bin/cat")
        commands = (";", "command-prompt", ";", "set-buffer", "-b", "after-startup", "unexpected")
        with terminal_client(
            server,
            None,
            "startup-prompt",
            stock_binary=os.environ[fixture],
            startup_commands=commands,
        ) as (master, _, client):
            client_marker(master, client, b":")
            observer.kill_session(session.id)
            assert client.wait(timeout=0.75) == 0
            client_marker(master, client, b"[exited]")
            assert not any(buffer.name == "after-startup" for buffer in observer.paste_buffers())


@pytest.mark.parametrize(
    "fixture",
    [None, "TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"],
    ids=["cxx", "3.4", "3.7"],
)
def test_prompt_retains_suffix_through_sourced_wait(
    server: str, tmp_path: Path, fixture: str | None
) -> None:
    """Retain suffix keys through sourced waits while another connection progresses."""
    fifo = tmp_path / "prompt.conf"
    os.mkfifo(fifo, 0o600)
    with tmux_cxx.ServerConnection(server) as observer:
        observer.create_session("source-prompt", "printf 'source-ready\\n'; exec /bin/cat")
        binary = os.environ[fixture] if fixture is not None else None
        with terminal_client(server, None, "source-prompt", stock_binary=binary) as (
            master,
            _,
            client,
        ):
            client_marker(master, client, b"source-ready")
            os.write(
                master,
                f"\x02:display-message -p source-open; source-file '{fifo}'; "
                "set-buffer -b caller done\rq\x02d".encode(),
            )
            client_marker(master, client, b"source-open")
            observer.set_paste_buffer("independent", b"responsive")
            assert client.poll() is None
            with subprocess.Popen(
                [
                    sys.executable,
                    "-c",
                    "import pathlib,sys; pathlib.Path(sys.argv[1]).write_text(sys.argv[2])",
                    str(fifo),
                    "display-message -p file-open\nwait-for prompt-release\n"
                    "set-buffer -b sourced done\n",
                ],
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
            ) as writer:
                try:
                    client_marker(master, client, b"file-open")
                    writer.communicate(timeout=0.75)
                    assert writer.returncode == 0
                    assert {buffer.name for buffer in observer.paste_buffers()} == {"independent"}
                    assert client.poll() is None
                    observer.signal_wait_channel("prompt-release")
                    assert client.wait(timeout=0.75) == 0
                finally:
                    if writer.poll() is None:
                        writer.kill()
                        writer.communicate(timeout=0.15)
            assert observer.read_paste_buffer("sourced") == b"done"
            assert observer.read_paste_buffer("caller") == b"done"


@pytest.mark.parametrize(
    "fixture",
    [None, "TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"],
    ids=["cxx", "3.4", "3.7"],
)
def test_prompt_editors_are_local_and_suffix_uses_new_selection(
    server: str, fixture: str | None
) -> None:
    """Keep editors separate and route suffix bytes after the submitted pane selection."""
    with tmux_cxx.ServerConnection(server) as observer:
        session = observer.create_session("editors", "printf 'editors-ready\\n'; exec /bin/cat")
        other = observer.split_pane(
            session.pane, tmux_cxx.PaneSplitOrientation.LEFT_RIGHT, "/bin/cat"
        )
        observer.select_pane(session.pane)
        binary = os.environ[fixture] if fixture is not None else None
        with (
            terminal_client(server, None, "editors", stock_binary=binary) as first,
            terminal_client(server, None, "editors", stock_binary=binary) as second,
        ):
            first_master, _, first_client = first
            second_master, _, second_client = second
            client_marker(first_master, first_client, b"editors-ready")
            client_marker(second_master, second_client, b"editors-ready")
            os.write(first_master, b"\x02:missing-first-command")
            client_marker(first_master, first_client, b"missing-first-command")
            os.write(second_master, b"\x02:set-buffer -b editor-two independent")
            client_marker(second_master, second_client, b"independent")
            os.write(first_master, b"\r")
            client_marker(first_master, first_client, b"unsupported stock command")
            os.write(second_master, b"!")
            second_output = client_marker(second_master, second_client, b"independent!")
            assert b"unsupported stock command" not in second_output
            os.write(second_master, b"\r\x02d")
            assert second_client.wait(timeout=0.75) == 0
            assert observer.read_paste_buffer("editor-two") == b"independent!"
            os.write(
                first_master,
                f"\x02:select-pane -t %{other.id}\rselected-pane-input\n".encode(),
            )
            assert b"selected-pane-input" in observer.wait_pane_output(
                other.id, b"selected-pane-input", 500
            )
            assert b"selected-pane-input" not in observer.read_pane_output(session.pane)
            for pane in (session.pane, other.id):
                assert b"missing-first-command" not in observer.read_pane_output(pane)
                assert b"editor-two" not in observer.read_pane_output(pane)
            os.write(first_master, b"\x02d")
            assert first_client.wait(timeout=0.75) == 0


@pytest.mark.parametrize(
    "fixture",
    [None, "TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"],
    ids=["cxx", "3.4", "3.7"],
)
def test_prompt_renders_executes_and_recovers(server: str, fixture: str | None) -> None:
    """Render without another key, show command output, recover from parse errors, and detach."""
    with tmux_cxx.ServerConnection(server) as observer:
        session = observer.create_session(
            "prompt", "stty -echo; printf 'prompt-ready\\n'; exec /bin/cat"
        )
        binary = os.environ[fixture] if fixture is not None else None
        with terminal_client(server, None, "prompt", stock_binary=binary) as (master, _, client):
            client_marker(master, client, b"prompt-ready")
            discard_terminal_output(master)
            os.write(master, b"\x02:")
            client_marker(master, client, b":")
            os.write(master, b"display-message -p '#{session_name}-output'\r")
            client_marker(master, client, b"prompt-output")
            mode = observer.copy_mode(session.pane).mode
            assert mode is not None and isinstance(mode.source, tmux_cxx.CommandOutputSource)
            os.write(master, b"q\x02:missing-prompt-command\r")
            client_marker(master, client, b"unsupported stock command")
            os.write(master, b"\x02:set-buffer -b prompt-ok yes\r\x02d")
            assert client.wait(timeout=0.75) == 0
            assert observer.read_paste_buffer("prompt-ok") == b"yes"
            assert observer.sessions()[0].id == session.id


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
@pytest.mark.parametrize("editor_closes", [False, True], ids=["parse-error", "editor-closes"])
def test_external_prompt_preserves_error_recipient(
    server: str, fixture: str, editor_closes: bool
) -> None:
    """Send parse feedback to the editor and editor closure to the invoking command client."""
    with tmux_cxx.ServerConnection(server) as observer:
        session = observer.create_session(
            "external-prompt", "printf 'external-ready\\n'; exec /bin/cat"
        )
        with terminal_client(server, None, "external-prompt") as (master, _, terminal):
            client_marker(master, terminal, b"external-ready")
            binary = os.environ[fixture]
            arguments = [
                binary,
                "-N",
                "-f",
                "/dev/null",
                "-S",
                server,
                "command-prompt",
                ";",
                "display-message",
                "-p",
                "caller-kept",
            ]
            with subprocess.Popen(
                arguments,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                env=stock_fixture_environment(binary),
            ) as command:
                try:
                    client_marker(master, terminal, b":")
                    if editor_closes:
                        observer.kill_session(session.id)
                        assert terminal.wait(timeout=0.75) == 0
                        client_marker(master, terminal, b"[exited]")
                    else:
                        os.write(master, b"missing-prompt-command\r")
                        client_marker(master, terminal, b"unsupported stock command")
                    output, error = command.communicate(timeout=0.75)
                    if editor_closes:
                        assert command.returncode == 1 and output == b""
                        assert b"prompt editor is closed" in error
                    else:
                        assert (
                            command.returncode == 0 and output == b"caller-kept\n" and error == b""
                        )
                finally:
                    if command.poll() is None:
                        command.kill()
                        command.communicate(timeout=0.15)
            if not editor_closes:
                os.write(master, b"\x02d")
                assert terminal.wait(timeout=0.75) == 0
