"""Compare runtime key commands and retained definitions with owned stock tmux servers."""

import os
import subprocess
from collections.abc import Generator
from contextlib import contextmanager
from pathlib import Path

import pytest
import tmux_cxx

from tests.compat.test_cpp_terminal_client import client_marker, terminal_client
from tests.conftest import run_stock_command, stock_fixture_environment


@contextmanager
def key_reference(server: str, binary: str) -> Generator[list[str]]:
    """Own one stock reference daemon with isolated key tables and a persistent fixture session."""
    socket = Path(server).with_name("key-reference")
    assert not socket.exists()
    endpoint = [binary, "-f", "/dev/null", "-S", str(socket)]
    environment = stock_fixture_environment(binary)
    try:
        run_stock_command(
            endpoint, "new-session", "-d", "-s", "keys", "/bin/cat", environment=environment
        )
        run_stock_command(
            endpoint, "set-option", "-g", "assume-paste-time", "0", environment=environment
        )
        yield endpoint
    finally:
        if socket.exists():
            run_stock_command(endpoint, "kill-server", environment=environment)
        socket.unlink(missing_ok=True)


# Independent stock daemons establish command compatibility without mutating shared fixtures.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_stock_key_definitions_preserve_bodies_and_declared_listing(
    server: str, fixture: str
) -> None:
    """Match replacement and removal with declared modern spacing and singleton stdout output."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]

    def run(endpoint: list[str], *arguments: str) -> bytes:
        """Require one bounded stock invocation to succeed before inspecting its output."""
        return run_stock_command(endpoint, *arguments, environment=environment)

    with tmux_cxx.ServerConnection(server) as observer, key_reference(server, binary) as reference:
        observer.create_session("keys", "/bin/cat")
        for endpoint in (candidate, reference):
            run(
                endpoint,
                "bind",
                "-nT",
                "custom",
                "-N",
                "description",
                "x",
                "setb",
                "-b",
                "value",
                "two words; literal",
            )
            run(
                endpoint,
                "bind-key",
                "-T",
                "custom",
                "C-a",
                "setb -b first one; set-buffer -b second two",
            )
        expected = (
            b"bind-key  -T custom C-a set-buffer -b first one \\; set-buffer -b second two\n"
            b'bind-key  -T custom x   set-buffer -b value "two words; literal"\n'
        )
        assert run(candidate, "lsk", "-Tcustom") == expected
        stock = run(reference, "list-keys", "-T", "custom")
        assert (
            sorted(stock.replace(b"bind-key -T", b"bind-key  -T").splitlines())
            == expected.splitlines()
        )
        tables = observer.key_tables().tables
        binding = next(table for table in tables if table.name == "custom").bindings[1]
        assert binding.key == "x" and binding.note == "description"
        assert binding.commands[0].arguments[-1] == b"two words; literal"

        for endpoint in (candidate, reference):
            failed = subprocess.run(
                [*endpoint, "bind-key", "-T", "custom", "x", "missing-key-command"],
                env=environment,
                capture_output=True,
                timeout=0.9,
            )
            assert failed.returncode != 0 and failed.stderr
        assert run(candidate, "list-keys", "-T", "custom") == expected
        unchanged = run(reference, "list-keys", "-T", "custom")
        assert (
            sorted(unchanged.replace(b"bind-key -T", b"bind-key  -T").splitlines())
            == expected.splitlines()
        )
        for endpoint in (candidate, reference):
            run(endpoint, "unbind-key", "-T", "custom", "C-a")
        singleton = b'bind-key  -T custom x set-buffer -b value "two words; literal"\n'
        assert run(candidate, "list-keys", "-T", "custom") == singleton
        assert b"set-buffer -b value" in run(candidate, "list-keys")
        # Pinned tmux 3.7 cmd-list-keys.c sends a one-row result to client status.
        stock_singleton = run(reference, "list-keys", "-T", "custom")
        assert stock_singleton == (
            b""
            if fixture == "TMUX_CXX_MODERN_STOCK_CLIENT"
            else singleton.replace(b"bind-key  -T", b"bind-key -T")
        )
        for endpoint in (candidate, reference):
            run(endpoint, "unbind", "-aT", "custom")
            for arguments in (("unbind-key", "-T", "custom", "x"), ("unbind-key", "-aT", "custom")):
                failed = subprocess.run(
                    [*endpoint, *arguments], env=environment, capture_output=True, timeout=0.9
                )
                assert failed.returncode != 0 and failed.stderr
            run(endpoint, "unbind-key", "-a")
            run(endpoint, "unbind-key", "x")


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_unsupported_key_forms_reject_before_group_effects(server: str, fixture: str) -> None:
    """Reject repeat, mouse, Any, note-only, quiet, and listing modifiers before mutations."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    endpoint = [binary, "-N", "-f", "/dev/null", "-S", server]
    with tmux_cxx.ServerConnection(server) as observer:
        observer.create_session("keys", "/bin/cat")
        run_stock_command(
            endpoint, "bind-key", "-T", "kept", "x", "set-buffer retained", environment=environment
        )
        before = run_stock_command(endpoint, "list-keys", "-T", "kept", environment=environment)
        for arguments in (
            ("bind-key", "-r", "x", "set-buffer changed"),
            ("bind-key", "Any", "set-buffer changed"),
            ("bind-key", "MouseDown1Pane", "set-buffer changed"),
            ("bind-key", "-N", "note", "x"),
            ("unbind-key", "-qT", "kept", "x"),
            ("unbind-key", "-aT", "kept", "x"),
            ("list-keys", "-1T", "kept"),
            ("list-keys", "-T", "kept", "x"),
            ("list-keys", "-N"),
            ("list-keys", "-F", "#{key_command}"),
            ("switch-client", "-T", "kept", "-t", "keys"),
        ):
            failed = subprocess.run(
                [*endpoint, "set-buffer", "-b", "forbidden", "changed", ";", *arguments],
                env=environment,
                capture_output=True,
                timeout=0.9,
            )
            assert failed.returncode != 0 and failed.stderr, arguments
            assert (
                run_stock_command(endpoint, "list-keys", "-T", "kept", environment=environment)
                == before
            )
            with pytest.raises(tmux_cxx.TmuxError) as absent:
                observer.read_paste_buffer("forbidden")
            assert absent.value.code == "not_found"


# Real terminals, reference daemons, and waiting definitions belong in the outer loop.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_runtime_keys_match_stock_table_ownership_and_waits(server: str, fixture: str) -> None:
    """Compare table ownership, mode routing, self-rebinding, and waiting definitions."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]

    def run(endpoint: list[str], *arguments: str) -> bytes:
        """Require one bounded stock invocation to complete on the selected owned endpoint."""
        return run_stock_command(endpoint, *arguments, environment=environment)

    def body(label: str) -> str:
        """Create an observable binding completion without timing assumptions."""
        return f"set-buffer -b hit {label}; wait-for -S key-done"

    with tmux_cxx.ServerConnection(server) as observer, key_reference(server, binary) as reference:
        for endpoint in (candidate, reference):
            socket = server if endpoint is candidate else endpoint[-1]
            run(
                endpoint,
                "new-session",
                "-d",
                "-s",
                "key-main",
                "printf 'key-ready\\n'; exec /bin/cat",
            )
            run(
                endpoint,
                "new-session",
                "-d",
                "-s",
                "key-other",
                "printf 'other-ready\\n'; exec /bin/cat",
            )
            run(endpoint, "new-window", "-d", "-t", "key-main:7", "/bin/cat")
            pane = (
                run(endpoint, "display-message", "-p", "-t", "key-main:0", "#{pane_id}")
                .decode()
                .strip()
            )
            run(endpoint, "bind-key", "-n", "x", body("root"))
            run(endpoint, "bind-key", "x", body("prefix"))
            run(endpoint, "bind-key", "-T", "custom", "x", body("custom"))

            def read_buffer(name: str = "hit", endpoint: list[str] = endpoint) -> bytes:
                """Read committed buffer bytes through the endpoint's supported observer."""
                return (
                    observer.read_paste_buffer(name)
                    if endpoint is candidate
                    else run(endpoint, "show-buffer", "-b", name)
                )

            def press(
                master: int, keys: bytes, expected: bytes, endpoint: list[str] = endpoint
            ) -> None:
                """Await explicit completion before checking the retained command body's effect."""
                assert os.write(master, keys) == len(keys)
                run(endpoint, "wait-for", "key-done")
                assert read_buffer() == expected

            with (
                terminal_client(socket, None, "key-main", stock_binary=binary) as (
                    first,
                    inspection,
                    first_client,
                ),
                terminal_client(socket, None, "key-other", stock_binary=binary) as (
                    second,
                    _,
                    second_client,
                ),
            ):
                client_marker(first, first_client, b"key-ready")
                client_marker(second, second_client, b"other-ready")
                target = os.ttyname(inspection)
                press(first, b"x", b"root")
                press(first, b"\x02x", b"prefix")
                run(
                    endpoint,
                    "switch-client",
                    "-c",
                    target.removeprefix("/dev/") + ":",
                    "-T",
                    "custom",
                )
                failed = subprocess.run(
                    [*endpoint, "switch-client", "-c", "/dev/missing-terminal", "-T", "root"],
                    env=environment,
                    capture_output=True,
                    timeout=0.9,
                )
                assert failed.returncode != 0 and failed.stderr
                press(first, b"x", b"custom")
                press(second, b"x", b"root")

                run(endpoint, "switchc", "-c", target, "-T", "custom")
                run(endpoint, "unbind-key", "-T", "custom", "x")
                run(endpoint, "bind-key", "-T", "custom", "x", body("recreated"))
                press(first, b"x", b"root")
                run(endpoint, "switchc", "-c", target, "-T", "custom")
                press(first, b"x", b"recreated")
                run(endpoint, "switchc", "-c", target, "-T", "custom")
                run(endpoint, "unbind-key", "-aT", "custom")
                run(endpoint, "bind-key", "-T", "custom", "x", body("fresh"))
                press(first, b"x", b"root")

                run(endpoint, "unbind-key", "-an")
                run(endpoint, "bind-key", "-n", "x", body("new-root"))
                press(first, b"x", b"new-root")
                run(endpoint, "bind-key", "n", body("overridden"))
                run(endpoint, "unbind-key", "n")
                press(first, b"\x02n\x02x", b"prefix")
                assert (
                    run(endpoint, "display-message", "-p", "-t", "key-main", "#{window_index}")
                    == b"0\n"
                )

                for style, table in (("emacs", "copy-mode"), ("vi", "copy-mode-vi")):
                    run(endpoint, "set-option", "-w", "-t", "key-main:0", "mode-keys", style)
                    run(
                        endpoint,
                        "bind-key",
                        "-T",
                        table,
                        "x",
                        "send-keys -X cancel; " + body(table),
                    )
                    run(endpoint, "copy-mode", "-t", pane)
                    press(first, b"x", table.encode())
                    if endpoint is candidate:
                        assert observer.copy_mode(int(pane[1:])).mode is None
                    else:
                        assert (
                            run(endpoint, "display-message", "-p", "-t", pane, "#{pane_in_mode}")
                            == b"0\n"
                        )

                run(
                    endpoint,
                    "bind-key",
                    "-n",
                    "s",
                    f"bind-key -n s '{body('self-later')}'; " + body("self-first"),
                )
                press(first, b"s", b"self-first")
                press(first, b"s", b"self-later")
                run(
                    endpoint,
                    "set-hook",
                    "-t",
                    "key-main",
                    "after-select-window",
                    "rename-window -t key-main:7 '#{window_name}-explicit'",
                )
                run(
                    endpoint,
                    "set-hook",
                    "-t",
                    "key-main",
                    "after-rename-window",
                    "wait-for -S key-entered; wait-for key-release; "
                    "rename-window -t key-main:7 resumed; "
                    "set-hook -Rt key-main after-select-window",
                )
                run(
                    endpoint,
                    "bind-key",
                    "w",
                    "rename-window -t key-main:7 key-trigger; " + body("retained"),
                )
                assert os.write(first, b"\x02w") == 2
                run(endpoint, "wait-for", "key-entered")
                run(endpoint, "bind-key", "w", body("replacement"))
                run(endpoint, "set-buffer", "-b", "automatic-hook", "suppressed")
                run(
                    endpoint,
                    "set-hook",
                    "-t",
                    "key-main",
                    "after-rename-window",
                    "set-buffer -b automatic-hook unexpected",
                )
                press(second, b"x", b"new-root")
                run(endpoint, "wait-for", "-S", "key-release")
                run(endpoint, "wait-for", "key-done")
                assert read_buffer() == b"retained"
                assert read_buffer("automatic-hook") == b"suppressed"
                assert (
                    run(endpoint, "display-message", "-p", "-t", "key-main:7", "#{window_name}")
                    == b"resumed-explicit\n"
                )
                press(first, b"\x02w", b"replacement")
                run(endpoint, "detach-client", "-s", "key-main")
                run(endpoint, "detach-client", "-s", "key-other")
                assert first_client.wait(timeout=0.75) == 0
                assert second_client.wait(timeout=0.75) == 0
