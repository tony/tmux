"""Verify that C++, Python, Node, and an unmodified stock client share one server."""

import asyncio
import os
import subprocess
from pathlib import Path

import pytest
import tmux_cxx

from tests.compat.test_cpp_terminal_client import client_marker, terminal_client
from tests.conftest import fixture_environment, stock_fixture_environment

ROOT = Path(__file__).resolve().parents[2]


def test_all_clients_share_persistent_state(server: str) -> None:
    """Cross all real adapters, exercise PTY bytes and a failure, then verify persistence."""
    environment = fixture_environment()
    created = subprocess.check_output(
        [os.environ["TMUX_CXX_DAEMON"], "--socket", server, "create", "native", "/bin/sh"],
        text=True,
        env=environment,
        timeout=0.9,
    )
    session_id, pane_id = map(int, created.split())
    with tmux_cxx.ServerConnection(server) as connection:
        connection.rename_session(session_id, "python")
        connection.send_pane_input(pane_id, b"printf 'shared-%s\\n' key-ready\n")
        connection.wait_pane_output(pane_id, b"shared-key-ready", 500)
        with terminal_client(server, None, "python") as (master, _, terminal):
            client_marker(master, terminal, b"shared-key-ready")
            attached = next(
                client
                for client in connection.clients()
                if client.session == session_id and client.has_terminal
            )
            connection.bind_key(
                "python-selected",
                "x",
                "set-buffer -b sync-selected python; wait-for -S sync-selection-done",
            )
            connection.select_client_key_table(attached.id, "python-selected")
            os.write(master, b"x")
            connection.wait_for_signal("sync-selection-done", 500)
            assert connection.read_paste_buffer("sync-selected") == b"python"

            async def select_async_table() -> None:
                """Await table selection before sending its key through the attached terminal."""
                async with tmux_cxx.AsyncServerConnection(server) as asynchronous:
                    await asynchronous.bind_key(
                        "async-selected",
                        "y",
                        "set-buffer -b async-selected asyncio; wait-for -S async-selection-done",
                    )
                    await asynchronous.select_client_key_table(attached.id, "async-selected")
                    os.write(master, b"y")
                    await asynchronous.wait_for_signal("async-selection-done", 500)
                    assert await asynchronous.read_paste_buffer("async-selected") == b"asyncio"

            asyncio.run(select_async_table())
            subprocess.run(
                [
                    str(ROOT / "_build/tools/node_current/bin/node"),
                    str(ROOT / "bindings/node/tests/shared_server.mjs"),
                    server,
                ],
                env=fixture_environment(preload=True),
                check=True,
                timeout=0.9,
            )
            os.write(master, b"n")
            connection.wait_for_signal("node-selection-done", 500)
            assert connection.read_paste_buffer("node-selected") == b"node"
            connection.detach_client(attached.id)
            assert terminal.wait(timeout=0.75) == 0
    stock = subprocess.check_output(
        [
            os.environ["TMUX_CXX_STOCK_CLIENT"],
            "-N",
            "-f",
            "/dev/null",
            "-S",
            server,
            "list-sessions",
            "-F",
            "#{session_name}:#{session_id}:#{pane_id}",
        ],
        text=True,
        env=stock_fixture_environment(os.environ["TMUX_CXX_STOCK_CLIENT"]),
        timeout=0.9,
    )
    assert stock == f"node:${session_id}:%{pane_id}\n"
    with tmux_cxx.ServerConnection(server) as connection:
        connection.send_pane_input(pane_id, b"printf 'shared-%s\\n' 'pty-token'\n")
        assert b"shared-pty-token" in connection.wait_pane_output(pane_id, b"shared-pty-token", 500)
        with pytest.raises(tmux_cxx.TmuxError) as failure:
            connection.rename_session(99999, "missing")
        assert failure.value.code == "not_found"
    with tmux_cxx.ServerConnection(server) as observer:
        assert observer.sessions()[0].id == session_id
