"""Compare hook assignment, inspection, and event effects with owned stock tmux servers."""

import os
import subprocess
from collections.abc import Generator
from contextlib import contextmanager
from pathlib import Path

import pytest
import tmux_cxx

from tests.compat.test_cpp_terminal_client import client_marker, terminal_client
from tests.compat.test_startup_configuration import configuration_writer
from tests.compat.test_stock_clients import read_control_until
from tests.compat.test_stock_command_queues import attached_control
from tests.conftest import OwnedServer, run_stock_command, stock_fixture_environment


# Real assignment queues distinguish the changed table, hook target, and inserted body order.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_assignment_after_hooks_match_stock(server: str, fixture: str) -> None:
    """Match assignment targets, repeated flags, self-replacement, and explicit firing order."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]

    def run(endpoint: list[str], *arguments: str) -> bytes:
        """Execute one bounded group against an owned reference or candidate endpoint."""
        return run_stock_command(endpoint, *arguments, environment=environment)

    cases = (
        (
            ["set", "-tignored", "-thooks", "prefix", "C-a"],
            "after-set-option",
            "hooks:0",
            "ignored,hooks",
        ),
        (
            ["set", "-g", "-tignored", "-thooks", "prefix2", "C-x"],
            "after-set-option",
            "hooks:0",
            "ignored,hooks",
        ),
        (["set", "-g", "-tmissing", "prefix", "C-a"], "after-set-option", "caller:1", "missing,"),
        (["set", "-gg", "prefix2", "C-x"], "after-set-option", "caller:1", ","),
        (["set", "-w", "-thooks:0", "mode-keys", "vi"], "after-set-option", "hooks:0", "hooks:0,"),
        (
            ["set", "-gw", "-thooks:0", "mode-keys", "emacs"],
            "after-set-option",
            "hooks:0",
            "hooks:0,",
        ),
        (
            ["set-hook", "-tignored", "-thooks", "session-renamed", ""],
            "after-set-hook",
            "hooks:0",
            "ignored,hooks",
        ),
        (
            ["set-hook", "-g", "-thooks", "session-renamed", ""],
            "after-set-hook",
            "hooks:0",
            "hooks,",
        ),
        (
            ["set-hook", "-g", "-tmissing", "session-renamed", ""],
            "after-set-hook",
            "caller:1",
            "missing,",
        ),
        (["set-hook", "-ut", "hooks", "session-renamed"], "after-set-hook", "hooks:0", "hooks,"),
        (["set-hook", "-R", "-tmissing", "unknown-hook"], "after-set-hook", "caller:1", "missing,"),
    )
    with (
        tmux_cxx.ServerConnection(server) as connection,
        hook_reference(server, binary) as reference,
    ):
        connection.create_session("hooks", "/bin/cat")
        for endpoint in (reference, candidate):
            run(endpoint, "new-session", "-d", "-scaller", "/bin/cat")
            run(endpoint, "new-window", "-d", "-tcaller:1", "/bin/cat")
            prefix = ["select-window", "-tcaller:0", ";", "select-window", "-tcaller:1", ";"]
            tail = [";", "display", "-p", "tail:#{session_name}:#{window_index}"]
            for hook in ("after-set-option", "after-set-hook"):
                for owner in ("hooks", "caller"):
                    run(
                        endpoint,
                        "set-hook",
                        f"-t{owner}",
                        hook,
                        "set-hook -u after-list-panes; display -p "
                        "'#{hook}:#{session_name}:#{window_index}:"
                        "#{hook_flag_t_0},#{hook_flag_t_1}'",
                    )
            for arguments, hook, owner, flags in cases:
                assert run(endpoint, *prefix, *arguments, *tail) == (
                    f"{hook}:{owner}:{flags}\ntail:caller:1\n".encode()
                ), arguments
            # Stock's window-option spelling has no assignable after-set-window-option hook.
            assert run(endpoint, *prefix, "setw", "-thooks:0", "mode-keys", "vi", *tail) == (
                b"tail:caller:1\n"
            )
            run(endpoint, "set-hook", "-thooks", "session-renamed", "display -p 'explicit:#{hook}'")
            assert run(endpoint, *prefix, "set-hook", "-Rt", "hooks", "session-renamed", *tail) == (
                b"after-set-hook:hooks:0:hooks,\nexplicit:session-renamed\ntail:caller:1\n"
            )
            for arguments in (
                ["set", "-thooks", "prefix", "NotAKey"],
                ["set", "-tmissing", "prefix", "C-a"],
                ["set-hook", "-tmissing", "session-renamed", ""],
                ["set-hook", "-thooks", "unknown-hook", ""],
            ):
                failed = subprocess.run(
                    [*endpoint, *prefix, *arguments, *tail],
                    env=environment,
                    capture_output=True,
                    timeout=0.9,
                )
                assert failed.returncode == 1 and failed.stdout == b"", arguments
            assert (
                run(
                    endpoint,
                    *prefix,
                    "set-hook",
                    "-thooks",
                    "after-set-hook",
                    "display -p replaced",
                    *tail,
                )
                == b"replaced\ntail:caller:1\n"
            )
            run(endpoint, "set-hook", "-g", "after-set-hook", "display -p inherited")
            assert run(endpoint, *prefix, "set-hook", "-ut", "hooks", "after-set-hook", *tail) == (
                b"inherited\ntail:caller:1\n"
            )


# Real command queues distinguish hook targets from enumerated rows and caller defaults.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_read_command_hooks_match_stock(server: str, fixture: str) -> None:
    """Match read-hook targets, missing display fallback, repeated flags, and suppression."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]

    def run(endpoint: list[str], *arguments: str) -> bytes:
        """Execute one bounded group against an owned reference or candidate endpoint."""
        return run_stock_command(endpoint, *arguments, environment=environment)

    cases = (
        (
            ["display", "-p", "-tignored", "-thooks:0.0", "-Fignored", "-Frow"],
            "after-display-message",
            "hooks:0.0 t=ignored,hooks:0.0 F=ignored,row f=,",
            [b"row"],
        ),
        (
            ["display", "-p", "-tmissing", "empty:#{session_name}"],
            "after-display-message",
            "caller:1.0 t=missing, F=, f=,",
            [b"empty:"],
        ),
        (
            ["display", "-pl", "-thooks:0.0", "#{literal}"],
            "after-display-message",
            "hooks:0.0 t=hooks:0.0, F=, f=,",
            [b"#{literal}"],
        ),
        (
            ["display", "-a", "-thooks:0.0"],
            "after-display-message",
            "hooks:0.0 t=hooks:0.0, F=, f=,",
            None,
        ),
        (
            ["lsp", "-as", "-tignored", "-thooks:0", "-Fignored", "-Frow", "-f1", "-f0"],
            "after-list-panes",
            "hooks:0.0 t=ignored,hooks:0 F=ignored,row f=1,0",
            [],
        ),
        (["lsp", "-Frow"], "after-list-panes", "caller:1.0 t=, F=row, f=,", [b"row"]),
        (
            ["lsw", "-a", "-tignored", "-thooks", "-Fignored", "-Frow", "-f1", "-f0"],
            "after-list-windows",
            "hooks:0.0 t=ignored,hooks F=ignored,row f=1,0",
            [],
        ),
        (
            ["lsw", "-thooks", "-Frow"],
            "after-list-windows",
            "hooks:0.0 t=hooks, F=row, f=,",
            [b"row"],
        ),
        (["lsw", "-Frow"], "after-list-windows", "caller:1.0 t=, F=row, f=,", [b"row", b"row"]),
    )
    with (
        tmux_cxx.ServerConnection(server) as connection,
        hook_reference(server, binary) as reference,
    ):
        connection.create_session("hooks", "/bin/cat")
        for endpoint in (reference, candidate):
            run(endpoint, "new-session", "-d", "-scaller", "/bin/cat")
            run(endpoint, "new-window", "-d", "-tcaller:1", "/bin/cat")
            prefix = ["select-window", "-tcaller:0", ";", "select-window", "-tcaller:1", ";"]
            tail = [";", "display", "-p", "tail:#{session_name}:#{window_index}.#{pane_index}"]
            for arguments, hook, expected, expected_rows in cases:
                for owner in ("hooks", "caller"):
                    run(
                        endpoint,
                        "set-hook",
                        f"-t{owner}",
                        hook,
                        "display -p 'hook:#{hook}:#{session_name}:#{window_index}.#{pane_index} "
                        "t=#{hook_flag_t_0},#{hook_flag_t_1} F=#{hook_flag_F_0},#{hook_flag_F_1} "
                        "f=#{hook_flag_f_0},#{hook_flag_f_1}'",
                    )
                output = run(
                    endpoint,
                    *prefix,
                    *arguments,
                    ";",
                    "set-hook",
                    "-u",
                    "-thooks",
                    hook,
                    ";",
                    "set-hook",
                    "-u",
                    "-tcaller",
                    hook,
                    *tail,
                ).splitlines()
                assert [line for line in output if line.startswith(b"hook:")] == [
                    f"hook:{hook}:{expected}".encode()
                ]
                assert output[-1] == b"tail:caller:1.0"
                if expected_rows is not None:
                    assert output[:-2] == expected_rows
            for hook in ("after-display-message", "after-list-panes", "after-list-windows"):
                run(endpoint, "set-hook", "-g", hook, "display -p unexpected")
            for arguments in (
                ["lsp", "-a", "-tmissing", "-Frow"],
                ["lsw", "-a", "-tmissing", "-Frow"],
                ["display", "-p", "-Frow", "message"],
            ):
                failed = subprocess.run(
                    [*endpoint, *prefix, *arguments, *tail],
                    env=environment,
                    capture_output=True,
                    timeout=0.9,
                )
                assert failed.returncode == 1 and failed.stdout == b""


# Real command queues establish untargeted hook ownership and nested suppression.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_untargeted_command_hooks_match_stock(server: str, fixture: str) -> None:
    """Match client-derived hook targets, retained caller defaults, flags, no-ops, and errors."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]

    def run(endpoint: list[str], *arguments: str) -> bytes:
        """Execute one command group on the owned endpoint with bounded completion."""
        return run_stock_command(endpoint, *arguments, environment=environment)

    cases = (
        (["bind", "-Tignored", "-Tchosen", "x", "display -p bound"], "after-bind-key"),
        (["lsk", "-Tignored", "-Tchosen"], "after-list-keys"),
        (["unbind", "-Tchosen", "x"], "after-unbind-key"),
        (["unbind", "-aTchosen"], "after-unbind-key"),
        (["unbind", "-n", "z"], "after-unbind-key"),
        (["setb", "-bignored", "-bchosen", "--", "bytes"], "after-set-buffer"),
        (["ls", "-Fignored", "-Frow"], "after-list-sessions"),
    )
    with (
        tmux_cxx.ServerConnection(server) as connection,
        hook_reference(server, binary) as reference,
    ):
        connection.create_session("hooks", "/bin/cat")
        for endpoint in (reference, candidate):
            run(endpoint, "new-session", "-d", "-srecent", "/bin/cat")
            run(endpoint, "new-window", "-d", "-thooks:1", "/bin/cat")
            prefix = ["select-window", "-thooks:0", ";", "select-window", "-thooks:1", ";"]
            tail = [";", "display", "-p", "tail:#{session_name}:#{window_index}.#{pane_index}"]
            for arguments, hook in cases:
                run(endpoint, "bind", "-Tchosen", "x", "display -p bound")
                run(endpoint, "bind", "-Tchosen", "y", "display -p other")
                run(endpoint, "set-hook", "-thooks", hook, "display -p wrong-owner")
                run(
                    endpoint,
                    "set-hook",
                    "-trecent",
                    hook,
                    "display -p 'hook:#{hook}:#{session_name}:#{window_index}.#{pane_index} "
                    "T=#{hook_flag_T_0},#{hook_flag_T_1} b=#{hook_flag_b_0},#{hook_flag_b_1} "
                    "F=#{hook_flag_F_0},#{hook_flag_F_1}'",
                )
                output = run(endpoint, *prefix, *arguments, *tail).splitlines()
                flags = {
                    "after-bind-key": "T=ignored,chosen b=, F=,",
                    "after-list-keys": "T=ignored,chosen b=, F=,",
                    "after-unbind-key": "T=chosen, b=, F=,",
                    "after-set-buffer": "T=, b=ignored,chosen F=,",
                    "after-list-sessions": "T=, b=, F=ignored,row",
                }[hook]
                if arguments == ["unbind", "-n", "z"]:
                    flags = "T=, b=, F=,"
                assert [line for line in output if line.startswith(b"hook:")] == [
                    f"hook:{hook}:recent:0.0 {flags}".encode()
                ]
                assert b"wrong-owner" not in output
                assert output[-1] == b"tail:hooks:1.0"
            for arguments in (
                ["bind", "-Tchosen", "x", "missing-command"],
                ["lsk", "-Tmissing"],
                ["unbind", "-Tmissing", "x"],
            ):
                failed = subprocess.run(
                    [*endpoint, *prefix, *arguments, *tail],
                    env=environment,
                    capture_output=True,
                    timeout=0.9,
                )
                assert failed.returncode == 1 and failed.stdout == b""
            run(
                endpoint,
                "set-hook",
                "-trecent",
                "after-bind-key",
                "bind -Tnested y 'display -p ignored'; display -p nested",
            )
            assert (
                run(endpoint, *prefix, "bind", "-Tchosen", "x", "display -p bound") == b"nested\n"
            )
            with attached_control(endpoint, environment, "hooks"):
                run(endpoint, "new-session", "-d", "-slatest", "/bin/cat")
                run(
                    endpoint,
                    "set-hook",
                    "-thooks",
                    "after-list-sessions",
                    "display -p 'attached:#{session_name}:#{window_index}.#{pane_index}'",
                )
                output = run(
                    endpoint,
                    "new-window",
                    "-trecent:2",
                    "/bin/cat",
                    ";",
                    "ls",
                    "-Frow",
                    *tail,
                ).splitlines()
                assert b"attached:hooks:1.0" in output
                assert output[-1] == b"tail:recent:2.0"


# Real creation and attachment establish hook targets independently of caller defaults.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_creation_hooks_match_stock(server: str, fixture: str) -> None:
    """Match created targets, detachment, attachment, repeated flags, errors, and nested hooks."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]

    def run(endpoint: list[str], *arguments: str) -> bytes:
        """Execute against one owned endpoint and require bounded command completion."""
        return run_stock_command(endpoint, *arguments, environment=environment)

    with (
        tmux_cxx.ServerConnection(server) as connection,
        hook_reference(server, binary) as reference,
    ):
        connection.create_session("hooks", "/bin/cat")
        for endpoint in (reference, candidate):
            run(endpoint, "new-session", "-d", "-s", "destination", "/bin/cat")
            run(endpoint, "new-window", "-d", "-t", "hooks:1", "/bin/cat")
            run(endpoint, "set-hook", "-t", "hooks", "after-new-session", "display -p wrong-owner")
            run(
                endpoint,
                "set-hook",
                "-g",
                "after-new-session",
                "display-message -p 'hook:#{session_name}:#{window_index}.#{pane_index} "
                "d=#{hook_flag_d} s=#{hook_flag_s_0},#{hook_flag_s_1} arg=#{hook_argument_0}'",
            )
            prefix = ["select-window", "-t", "hooks:0", ";", "select-window", "-t", "hooks:1", ";"]
            tail = [
                ";",
                "display-message",
                "-p",
                "tail:#{session_name}:#{window_index}.#{pane_index}",
            ]
            assert (
                run(
                    endpoint,
                    *prefix,
                    "new",
                    "-ddsignored",
                    "-sdetached",
                    "/bin/cat",
                    *tail,
                )
                == b"hook:detached:0.0 d=1 s=ignored,detached arg=/bin/cat\ntail:hooks:1.0\n"
            )
            with attached_control(endpoint, environment, "hooks") as control:
                assert control.stdin is not None and control.stdout is not None
                control.stdin.write(
                    b"new -signored -sattached /bin/cat; "
                    b"display-message -p 'tail:#{session_name}:#{window_index}.#{pane_index}'\n"
                )
                control.stdin.flush()
                output = read_control_until(control.stdout.fileno(), b"tail:attached:0.0")
                assert b"%error " not in output
                assert b"hook:attached:0.0 d= s=ignored,attached arg=/bin/cat\n" in output
            run(endpoint, "set-hook", "-t", "hooks", "after-new-window", "display -p wrong-owner")
            run(
                endpoint,
                "set-hook",
                "-t",
                "destination",
                "after-new-window",
                "display-message -p 'hook:#{session_name}:#{window_index}.#{pane_index} "
                "d=#{hook_flag_d} n=#{hook_flag_n_0},#{hook_flag_n_1} arg=#{hook_argument_0}'",
            )
            for index, flags, expected_d, caller in (
                (7, ["-dd"], "1", "hooks:1.0"),
                (8, [], "", "destination:8.0"),
            ):
                assert (
                    run(
                        endpoint,
                        *prefix,
                        "neww",
                        "-tignored",
                        f"-tdestination:{index}",
                        "-nignored",
                        "-ncreated",
                        *flags,
                        "/bin/cat",
                        *tail,
                    )
                    == (
                        f"hook:destination:{index}.0 d={expected_d} "
                        "n=ignored,created arg=/bin/cat\n"
                        f"tail:{caller}\n"
                    ).encode()
                )
            for command in (
                ("new-session", "-d", "-s", "detached", "/bin/cat"),
                ("new-window", "-d", "-t", "destination:7", "/bin/cat"),
            ):
                failed = subprocess.run(
                    [*endpoint, *command, *tail],
                    env=environment,
                    capture_output=True,
                    timeout=0.9,
                )
                assert failed.returncode == 1 and failed.stdout == b""
            run(
                endpoint,
                "set-hook",
                "-g",
                "after-new-session",
                "new-session -d -snested /bin/cat; display-message -p nested-session",
            )
            assert run(endpoint, "new-session", "-d", "-sparent", "/bin/cat") == b"nested-session\n"
            run(
                endpoint,
                "set-hook",
                "-t",
                "destination",
                "after-new-window",
                "new-window -d -t destination:10 -n nested /bin/cat; "
                "display-message -p nested-window",
            )
            assert (
                run(endpoint, "new-window", "-d", "-tdestination:9", "/bin/cat")
                == b"nested-window\n"
            )


# Real linked-window selections establish conditional insertion and new-pane hook ownership.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_pane_selection_and_split_hooks_match_stock(server: str, fixture: str) -> None:
    """Match selection, new-pane ownership, repeated flags, errors, and nested suppression."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]

    def run(endpoint: list[str], *arguments: str) -> bytes:
        """Execute against one owned endpoint and require bounded command completion."""
        return run_stock_command(endpoint, *arguments, environment=environment)

    with (
        tmux_cxx.ServerConnection(server) as connection,
        hook_reference(server, binary) as reference,
    ):
        source = connection.create_session("hooks", "/bin/cat")
        for endpoint in (reference, candidate):
            pane = run(endpoint, "display-message", "-pt", "hooks:0", "#{pane_id}").decode().strip()
            if endpoint is candidate:
                recent = connection.create_session("recent", "/bin/cat")
                for index in (7, 9):
                    connection.link_window(source.window, recent.id, index)
            else:
                run(endpoint, "new-session", "-d", "-s", "recent", "/bin/cat")
                for index in (7, 9):
                    run(endpoint, "link-window", "-d", "-s", "hooks:0", "-t", f"recent:{index}")
            run(endpoint, "select-window", "-t", "recent:9")
            run(endpoint, "split-window", "-h", "-t", pane, "/bin/cat")
            for hook in ("after-select-pane", "after-split-window"):
                run(endpoint, "set-hook", "-t", "hooks", hook, "display-message -p wrong-owner")
                run(
                    endpoint,
                    "set-hook",
                    "-t",
                    "recent",
                    hook,
                    "display-message -p '#{hook} #{session_name}:#{window_index}.#{pane_index} "
                    "arg=#{hook_argument_0} h=#{hook_flag_h} Z=#{hook_flag_Z} "
                    "t=#{hook_flag_t_0},#{hook_flag_t_1}'",
                )
            tail = [
                ";",
                "display-message",
                "-p",
                "tail:#{session_name}:#{window_index}.#{pane_index}",
            ]
            assert (
                run(endpoint, "selectp", "-ZZ", "-tignored", f"-t{pane}", *tail)
                == (
                    f"after-select-pane recent:9.0 arg= h= Z=1 t=ignored,{pane}\ntail:recent:9.0\n"
                ).encode()
            )
            run(endpoint, "select-window", "-t", "recent:0")
            assert run(endpoint, "select-pane", "-t", pane, *tail) == b"tail:recent:0.0\n"
            assert (
                run(endpoint, "splitw", "-hh", "-ZZ", "-tignored", f"-t{pane}", "/bin/cat", *tail)
                == (
                    f"after-split-window recent:7.1 arg=/bin/cat h=1 Z=1 t=ignored,{pane}\n"
                    "tail:recent:7.1\n"
                ).encode()
            )
            for command in (
                ("select-pane", "-t", "%999999"),
                ("split-window", "-h", "-t", "%999999", "/bin/cat"),
            ):
                failed = subprocess.run(
                    [*endpoint, *command, *tail],
                    env=environment,
                    capture_output=True,
                    timeout=0.9,
                )
                assert failed.returncode == 1 and failed.stdout == b""
            run(
                endpoint,
                "set-hook",
                "-t",
                "recent",
                "after-split-window",
                f"select-pane -t '{pane}'; split-window -v /bin/cat; display-message -p nested",
            )
            assert run(endpoint, "split-window", "-h", "-t", pane, "/bin/cat") == b"nested\n"


# Owned stock servers establish resize/layout hook targets, repeated flags, and suppression.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_resize_and_layout_after_hooks_match_stock(server: str, fixture: str) -> None:
    """Match linked targets, repeated flags, no-op hooks, failures, and nested suppression."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]

    def run(endpoint: list[str], *arguments: str) -> bytes:
        """Execute against one owned endpoint and require bounded command completion."""
        return run_stock_command(endpoint, *arguments, environment=environment)

    with (
        tmux_cxx.ServerConnection(server) as connection,
        hook_reference(server, binary) as reference,
    ):
        source = connection.create_session("hooks", "/bin/cat")
        for endpoint in (reference, candidate):
            pane = run(endpoint, "display-message", "-pt", "hooks:0", "#{pane_id}").decode().strip()
            if endpoint is candidate:
                recent = connection.create_session("recent", "/bin/cat")
                for index in (7, 9):
                    connection.link_window(source.window, recent.id, index)
            else:
                run(endpoint, "new-session", "-d", "-s", "recent", "/bin/cat")
                for index in (7, 9):
                    run(endpoint, "link-window", "-d", "-s", "hooks:0", "-t", f"recent:{index}")
            run(endpoint, "select-window", "-t", "recent:9")
            run(endpoint, "split-window", "-h", "-t", pane, "/bin/cat")
            active = (
                run(endpoint, "display-message", "-pt", "hooks:0", "#{pane_id}").decode().strip()
            )
            for hook in ("after-resize-pane", "after-select-layout"):
                run(endpoint, "set-hook", "-t", "hooks", hook, "display-message -p wrong-owner")
            run(
                endpoint,
                "set-hook",
                "-t",
                "recent",
                "after-resize-pane",
                "display-message -p '#{hook} #{session_name}:#{window_index}.#{pane_index} "
                "arg=#{hook_argument_0} R=#{hook_flag_R} Z=#{hook_flag_Z} "
                "x=#{hook_flag_x} xs=#{hook_flag_x_0},#{hook_flag_x_1}'",
            )
            for flags, facts in (
                (("-RR", "2"), "arg=2 R=1 Z= x= xs=,"),
                (("-x1", "-x25"), "arg= R= Z= x=25 xs=1,25"),
                (("-x1", "-x25"), "arg= R= Z= x=25 xs=1,25"),
                (("-ZZ",), "arg= R= Z=1 x= xs=,"),
            ):
                assert (
                    run(endpoint, "resizep", "-tignored", f"-t{pane}", *flags)
                    == (f"after-resize-pane recent:9.0 {facts}\n").encode()
                )
            run(endpoint, "resize-pane", "-Z", "-t", pane)
            run(endpoint, "select-pane", "-t", active)
            run(
                endpoint,
                "set-hook",
                "-t",
                "recent",
                "after-select-layout",
                "display-message -p '#{hook} #{session_name}:#{window_index}.#{pane_index} "
                "arg=#{hook_argument_0} n=#{hook_flag_n} p=#{hook_flag_p} "
                "t=#{hook_flag_t_0},#{hook_flag_t_1}'",
            )
            for flags, facts in (
                (("even-vertical",), "arg=even-vertical n= p="),
                (("even-vertical",), "arg=even-vertical n= p="),
                (("-nn",), "arg= n=1 p="),
                (("-pp",), "arg= n= p=1"),
            ):
                assert (
                    run(
                        endpoint,
                        "selectl",
                        "-tignored",
                        "-trecent:7",
                        *flags,
                        ";",
                        "display-message",
                        "-p",
                        "tail:#{session_name}:#{window_index}",
                    )
                    == (
                        f"after-select-layout recent:7.1 {facts} t=ignored,recent:7\n"
                        "tail:recent:9\n"
                    ).encode()
                )
            for command in ("next-layout", "previous-layout"):
                assert run(endpoint, command, "-t", "recent:7") == b""
            for command in (
                ("resize-pane", "-R", "-t", "%999999"),
                ("select-layout", "-t", "absent:0", "even-horizontal"),
            ):
                failed = subprocess.run(
                    [*endpoint, *command, ";", "display-message", "-p", "tail"],
                    env=environment,
                    capture_output=True,
                    timeout=0.9,
                )
                assert failed.returncode == 1 and failed.stdout == b""
            run(
                endpoint,
                "set-hook",
                "-t",
                "recent",
                "after-select-layout",
                "resize-pane -Z; select-layout -n; display-message -p nested",
            )
            assert run(endpoint, "select-layout", "-n", "-t", "recent:7") == b"nested\n"


# Owned reference servers check paste hook ownership, empty buffers, and nested suppression.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_paste_after_hook_preserves_targets_flags_and_suppression(
    server: str, fixture: str
) -> None:
    """Match linked-pane hook lookup, repeated flags, empty default paste, and failed commands."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]

    def run(endpoint: list[str], *arguments: str) -> bytes:
        """Execute against one owned endpoint and require bounded command completion."""
        return run_stock_command(endpoint, *arguments, environment=environment)

    with (
        tmux_cxx.ServerConnection(server) as connection,
        hook_reference(server, binary) as reference,
    ):
        source = connection.create_session("hooks", "/bin/cat")
        for endpoint in (candidate, reference):
            pane = run(endpoint, "display-message", "-pt", "hooks:0", "#{pane_id}").decode().strip()
            if endpoint is candidate:
                recent = connection.create_session("recent", "/bin/cat")
                for index in (7, 9):
                    connection.link_window(source.window, recent.id, index)
            else:
                run(endpoint, "new-session", "-d", "-s", "recent", "/bin/cat")
                for index in (7, 9):
                    run(endpoint, "link-window", "-d", "-s", "hooks:0", "-t", f"recent:{index}")
            run(
                endpoint,
                "set-hook",
                "-t",
                "hooks",
                "after-paste-buffer",
                "display-message -p wrong-owner",
            )
            run(
                endpoint,
                "set-hook",
                "-t",
                "recent",
                "after-paste-buffer",
                "display-message -p '#{hook}|#{session_name}|#{window_index}|#{pane_index}|"
                "#{hook_flag_b}|#{hook_flag_b_0}|#{hook_flag_b_1}|#{hook_flag_t}'",
            )
            run(endpoint, "set-buffer", "-b", "selected", "payload")
            assert (
                run(
                    endpoint,
                    "pasteb",
                    "-b",
                    "absent",
                    "-bselected",
                    f"-t{pane}",
                    ";",
                    "display-message",
                    "-p",
                    "tail:#{session_name}:#{window_index}",
                )
                == (
                    f"after-paste-buffer|recent|7|0|selected|absent|selected|{pane}\n"
                    "tail:recent:0\n"
                ).encode()
            )
            assert (
                run(endpoint, "pasteb", f"-t{pane}")
                == (f"after-paste-buffer|recent|7|0||||{pane}\n").encode()
            )
            failed = subprocess.run(
                [
                    *endpoint,
                    "pasteb",
                    "-bmissing",
                    f"-t{pane}",
                    ";",
                    "display-message",
                    "-p",
                    "tail",
                ],
                env=environment,
                capture_output=True,
                timeout=0.9,
            )
            assert failed.returncode == 1 and failed.stdout == b""
            assert b"buffer" in failed.stderr
            run(
                endpoint,
                "set-hook",
                "-t",
                "recent",
                "after-paste-buffer",
                f"pasteb -bselected -t{pane}; display-message -p '#{{hook}}'",
            )
            assert run(endpoint, "pasteb", f"-t{pane}") == b"after-paste-buffer\n"


# Linked memberships and mode actions are compared with independently owned stock servers.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_mode_after_hooks_preserve_targets_flags_and_suppression(server: str, fixture: str) -> None:
    """Match shared-pane hook ownership, parsed flags, nested suppression, and command errors."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]

    def run(endpoint: list[str], *arguments: str) -> bytes:
        """Execute against one owned endpoint and require bounded command completion."""
        return run_stock_command(endpoint, *arguments, environment=environment)

    with (
        tmux_cxx.ServerConnection(server) as connection,
        hook_reference(server, binary) as reference,
    ):
        source = connection.create_session("hooks", "/bin/cat")
        for endpoint in (candidate, reference):
            pane = run(endpoint, "display-message", "-pt", "hooks:0", "#{pane_id}").decode().strip()
            if endpoint is candidate:
                recent = connection.create_session("recent", "/bin/cat")
                for index in (7, 9):
                    connection.link_window(source.window, recent.id, index)
            else:
                run(endpoint, "new-session", "-d", "-s", "recent", "/bin/cat")
                for index in (7, 9):
                    run(endpoint, "link-window", "-d", "-s", "hooks:0", "-t", f"recent:{index}")
            run(endpoint, "select-window", "-t", "recent:9")
            run(endpoint, "split-window", "-h", "-t", pane, "/bin/cat")
            for name in ("after-copy-mode", "after-send-keys"):
                run(endpoint, "set-hook", "-t", "hooks", name, "display-message -p wrong-owner")
                run(
                    endpoint,
                    "set-hook",
                    "-t",
                    "recent",
                    name,
                    "display-message -p '#{hook}|#{session_name}|#{window_index}|#{pane_index}|"
                    "#{hook_argument_0}|#{hook_flag_X}|#{hook_flag_t_0}|#{hook_flag_t_1}|"
                    "#{hook_flag_N}|#{hook_pane}'",
                )
            output = run(
                endpoint,
                "copy-mode",
                "-tignored",
                f"-t{pane}",
                ";",
                "send",
                "-XX",
                "-N1",
                "-N2",
                f"-t{pane}",
                "cursor-left",
                ";",
                "display-message",
                "-p",
                "tail:#{session_name}:#{window_index}",
            )
            assert (
                output
                == (
                    f"after-copy-mode|recent|9|0|||ignored|{pane}||\n"
                    f"after-send-keys|recent|9|0|cursor-left|1|{pane}||2|\n"
                    "tail:recent:9\n"
                ).encode()
            )
            run(
                endpoint,
                "set-hook",
                "-t",
                "recent",
                "after-copy-mode",
                f"send -Xt{pane} begin-selection; display-message -p '#{{hook}}'; "
                f"send -Xt{pane} cancel",
            )
            assert run(endpoint, "copy-mode", "-t", pane) == b"after-copy-mode\n"
            failed = subprocess.run(
                [*endpoint, "send", "-Xt", pane, "cancel", ";", "display-message", "-p", "tail"],
                env=environment,
                capture_output=True,
                timeout=0.9,
            )
            assert failed.returncode == 1 and failed.stdout == b""
            assert b"not in a mode" in failed.stderr


@pytest.mark.parametrize(
    "fixture",
    [None, "TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"],
    ids=["cxx", "3.4", "3.7"],
)
def test_window_key_retains_input_through_waiting_after_hook(
    server: str, fixture: str | None
) -> None:
    """Hold input through the selection hook while other clients progress."""
    with tmux_cxx.ServerConnection(server) as observer:
        session = observer.create_session("key-hooks", "printf 'key-ready\\n'; exec /bin/cat")
        second = observer.create_window(session.id, 7, "second", "/bin/cat")
        second_pane = observer.window(second.window).pane
        observer.set_hook(
            tmux_cxx.SessionHooks(session.id),
            "after-select-window",
            "wait-for -S key-entered; wait-for key-release; set-buffer -b hook-finished yes",
        )
        binary = os.environ[fixture] if fixture is not None else None
        with terminal_client(server, None, "key-hooks", stock_binary=binary) as (
            master,
            _,
            client,
        ):
            client_marker(master, client, b"key-ready")
            os.write(master, b"\x02nkey-suffix\r\x02d")
            observer.wait_for_signal("key-entered", 500)
            assert observer.sessions()[0].link == second.id
            assert client.poll() is None
            observer.set_paste_buffer("independent", b"responsive")
            assert {buffer.name for buffer in observer.paste_buffers()} == {"independent"}
            assert b"key-suffix" not in observer.read_pane_output(second_pane)
            observer.signal_wait_channel("key-release")
            assert client.wait(timeout=0.75) == 0
            assert observer.read_paste_buffer("hook-finished") == b"yes"
            assert b"key-suffix" in observer.wait_pane_output(second_pane, b"key-suffix", 500)


# Owned reference servers compare explicit insertion and target fallback across releases.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_explicit_hooks_keep_caller_and_trigger_context_separate(server: str, fixture: str) -> None:
    """Match explicit firing, flag precedence, literal names, and nested hook context."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]
    fields = (
        "#{hook}|#{hook_session_name}|#{hook_window_name}|#{hook_pane}|"
        "#{hook_arguments}|#{session_name}|#{window_index}"
    )
    with (
        tmux_cxx.ServerConnection(server) as connection,
        hook_reference(server, binary) as reference,
    ):
        connection.create_session("hooks", "/bin/cat")
        for endpoint in (candidate, reference):
            run_stock_command(
                endpoint, "new-session", "-d", "-s", "recent", "/bin/cat", environment=environment
            )
            for scope, label in ((["-g"], "global"), (["-t", "hooks"], "local")):
                run_stock_command(
                    endpoint,
                    "set-hook",
                    *scope,
                    "session-renamed",
                    f"display-message -p '{label}:{fields}'",
                    environment=environment,
                )
        for flags, name, extra, expected in (
            (["-t", "hooks"], "session-renamed", [], "local:session-renamed|||||hooks|0\n"),
            (
                ["-gawput", "hooks"],
                "session-renamed",
                ["unparsed '"],
                "local:session-renamed|||||hooks|0\n",
            ),
            (["-t", "missing"], "session-renamed", [], "global:session-renamed|||||recent|0\n"),
            (["-t", "hooks:99"], "session-renamed", [], "global:session-renamed|||||recent|0\n"),
            (["-t", "hooks"], "session-renamed[0]", [], ""),
            (["-t", "hooks"], "missing-hook", [], ""),
            (["-t", "hooks"], "", [], ""),
            (["-t", "missing"], "session-#{?session_name,renamed,closed}", [], ""),
            (
                ["-t", "hooks:99"],
                "session-#{?session_name,renamed,closed}",
                [],
                "global:session-renamed|||||recent|0\n",
            ),
            (
                ["-t", "hooks:0.99"],
                "session-#{?session_name,renamed,closed}",
                [],
                "global:session-renamed|||||recent|0\n",
            ),
            (
                ["-t", "hooks"],
                "session-#{?session_name,renamed,closed}",
                [],
                "local:session-renamed|||||hooks|0\n",
            ),
        ):
            for endpoint in (candidate, reference):
                output = run_stock_command(
                    endpoint,
                    "set-hook",
                    "-R",
                    *flags,
                    name,
                    *extra,
                    ";",
                    "display-message",
                    "-p",
                    f"tail:{fields}",
                    environment=environment,
                )
                assert output == (expected + "tail:|||||recent|0\n").encode(), (flags, name, output)
        for endpoint in (candidate, reference):
            run_stock_command(
                endpoint,
                "set-hook",
                "-t",
                "hooks",
                "after-rename-session",
                "set-hook -R session-renamed; display-message -p 'outer:#{hook}:#{hook_arguments}'",
                environment=environment,
            )
            output = run_stock_command(
                endpoint,
                "rename-session",
                "-t",
                "hooks",
                "hooks",
                environment=environment,
            )
            assert output == (
                b"local:session-renamed|||||hooks|0\nouter:after-rename-session:-t hooks hooks\n"
            )


# Attached reference clients supply format defaults independently of execution-target fallback.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_explicit_hook_name_uses_attached_client_defaults(server: str, fixture: str) -> None:
    """Keep target-client format defaults separate from the session used for fallback execution."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]
    with (
        tmux_cxx.ServerConnection(server) as connection,
        hook_reference(server, binary) as reference,
    ):
        connection.create_session("hooks", "/bin/cat")
        for endpoint in (candidate, reference):
            run_stock_command(
                endpoint,
                "set-hook",
                "-g",
                "session-renamed",
                "display-message -p '#{hook}:#{session_name}'",
                environment=environment,
            )
            with attached_control(endpoint, environment, "hooks") as control:
                run_stock_command(
                    endpoint,
                    "new-session",
                    "-d",
                    "-s",
                    "recent",
                    "/bin/cat",
                    environment=environment,
                )
                output = run_stock_command(
                    endpoint,
                    "set-hook",
                    "-Rt",
                    "missing",
                    "session-#{?session_name,renamed,closed}",
                    environment=environment,
                )
                assert output == b"session-renamed:recent\n"
                assert control.stdin is not None and control.stdout is not None
                control.stdin.write(
                    b"set-hook -Rt missing 'session-#{?session_name,renamed,closed}'\n"
                )
                control.stdin.flush()
                output = read_control_until(control.stdout.fileno(), b"%end ")
                assert b"session-renamed:recent\n" in output and b"%error " not in output


# Shared reference windows distinguish explicit identities from session-qualified pane targets.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_explicit_hook_targets_preserve_linked_membership(server: str, fixture: str) -> None:
    """Resolve shared identities through the recent session while retaining an explicit pane."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]
    with (
        tmux_cxx.ServerConnection(server) as connection,
        hook_reference(server, binary) as reference,
    ):
        source = connection.create_session("hooks", "/bin/cat")
        for endpoint in (candidate, reference):
            first_pane = (
                run_stock_command(
                    endpoint,
                    "display-message",
                    "-p",
                    "-t",
                    "hooks",
                    "#{pane_id}",
                    environment=environment,
                )
                .decode()
                .strip()
            )
            run_stock_command(
                endpoint,
                "split-window",
                "-h",
                "-t",
                first_pane,
                "/bin/cat",
                environment=environment,
            )
            run_stock_command(endpoint, "select-pane", "-t", first_pane, environment=environment)
            run_stock_command(
                endpoint,
                "new-session",
                "-d",
                "-s",
                "recent",
                "/bin/cat",
                environment=environment,
            )
            if endpoint is candidate:
                recent = next(
                    session for session in connection.sessions() if session.name == "recent"
                )
                connection.link_window(source.window, recent.id, 7)
            else:
                run_stock_command(
                    endpoint,
                    "link-window",
                    "-s",
                    "hooks:0",
                    "-t",
                    "recent:7",
                    environment=environment,
                )
            run_stock_command(
                endpoint,
                "set-hook",
                "-g",
                "session-renamed",
                "display-message -p '#{session_name}:#{window_index}:#{pane_index}'",
                environment=environment,
            )
            identities = (
                run_stock_command(
                    endpoint,
                    "display-message",
                    "-p",
                    "-t",
                    "hooks:0.1",
                    "#{window_id} #{pane_id}",
                    environment=environment,
                )
                .decode()
                .split()
            )
            for identity, pane_index in zip(identities, (0, 1), strict=True):
                output = run_stock_command(
                    endpoint,
                    "set-hook",
                    "-Rt",
                    identity,
                    "session-renamed",
                    environment=environment,
                )
                assert output == f"recent:7:{pane_index}\n".encode()
            run_stock_command(
                endpoint,
                "set-hook",
                "-pt",
                "hooks:0.1",
                "pane-mode-changed",
                "display-message -p '#{session_name}:#{window_index}:#{pane_index}:#{hook_pane}'",
                environment=environment,
            )
            output = run_stock_command(
                endpoint,
                "set-hook",
                "-Rt",
                "hooks:0.1",
                "pane-mode-changed",
                environment=environment,
            )
            assert output == b"hooks:0:1:\n"


# Real reference queues retain sparse members while a separate client replaces their definition.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_explicit_hook_wait_retains_selected_members(server: str, fixture: str) -> None:
    """Preserve waiting members and explicit firing while suppressing automatic hooks."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]
    with (
        tmux_cxx.ServerConnection(server) as connection,
        hook_reference(server, binary) as reference,
    ):
        connection.create_session("hooks", "/bin/cat")
        for endpoint in (candidate, reference):
            run_stock_command(
                endpoint,
                "set-hook",
                "-t",
                "hooks",
                "after-rename-session",
                "display-message -p 'explicit:#{hook}:#{hook_arguments}'",
                environment=environment,
            )
            run_stock_command(
                endpoint,
                "set-hook",
                "-t",
                "hooks",
                "session-renamed",
                "display-message -p 'before:#{hook}'; wait-for -S entered; wait-for release; "
                "rename-session -t hooks resumed; set-hook -Rt resumed after-rename-session; "
                "display-message -p 'after:#{hook}'",
                environment=environment,
            )
            run_stock_command(
                endpoint,
                "set-hook",
                "-t",
                "hooks",
                "session-renamed[7]",
                "display-message -p member-seven",
                environment=environment,
            )
            with subprocess.Popen(
                [
                    *endpoint,
                    "set-hook",
                    "-Rt",
                    "hooks",
                    "session-renamed",
                    ";",
                    "display-message",
                    "-p",
                    "tail:#{hook}",
                ],
                env=environment,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
            ) as caller:
                try:
                    run_stock_command(endpoint, "wait-for", "entered", environment=environment)
                    run_stock_command(
                        endpoint,
                        "set-hook",
                        "-t",
                        "hooks",
                        "session-renamed",
                        "set-buffer -b resumed-event delivered; wait-for -S event-delivered",
                        environment=environment,
                    )
                    run_stock_command(
                        endpoint, "wait-for", "-S", "release", environment=environment
                    )
                    output, error = caller.communicate(timeout=0.9)
                    assert caller.returncode == 0 and not error, error
                    assert (
                        output == b"before:session-renamed\nexplicit:after-rename-session:\n"
                        b"after:session-renamed\nmember-seven\ntail:\n"
                    )
                    run_stock_command(
                        endpoint, "wait-for", "event-delivered", environment=environment
                    )
                    event = (
                        connection.read_paste_buffer("resumed-event")
                        if endpoint is candidate
                        else run_stock_command(
                            endpoint, "show-buffer", "-b", "resumed-event", environment=environment
                        )
                    )
                    assert event == b"delivered"
                finally:
                    if caller.poll() is None:
                        caller.kill()
                        caller.communicate(timeout=0.9)


# Owned stock servers compare parsed format facts across real queue suspension.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_command_hook_formats_survive_waits_and_replacement(server: str, fixture: str) -> None:
    """Retain parsed flags and positionals across waits without leaking formats to the caller."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]
    fields = (
        "#{hook}|#{hook_arguments}|#{hook_argument_0}|#{hook_argument_1}|"
        "#{hook_flag_t}|#{hook_flag_t_0}|#{hook_flag_t_1}|#{hook_flag_t_2}|"
        "#{hook_session_name}|#{session_name}"
    )
    outputs = []
    with (
        tmux_cxx.ServerConnection(server) as connection,
        hook_reference(server, binary) as reference,
    ):
        connection.create_session("hooks", "/bin/cat")
        for endpoint in (candidate, reference):
            run_stock_command(
                endpoint,
                "set-hook",
                "-g",
                "after-rename-session",
                f"display-message -p 'before:{fields}'; wait-for -S entered; "
                f"wait-for release; display-message -p 'after:{fields}'",
                environment=environment,
            )
            with subprocess.Popen(
                [
                    *endpoint,
                    "rename",
                    "-tignored",
                    "-t",
                    "hooks",
                    "--",
                    "name #{session_name}",
                    ";",
                    "display-message",
                    "-p",
                    f"parent:{fields}",
                ],
                env=environment,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
            ) as caller:
                try:
                    run_stock_command(endpoint, "wait-for", "entered", environment=environment)
                    assert caller.poll() is None
                    run_stock_command(
                        endpoint,
                        "set-hook",
                        "-g",
                        "after-rename-session",
                        "display-message -p replacement",
                        environment=environment,
                    )
                    run_stock_command(
                        endpoint,
                        "rename-session",
                        "-t",
                        "name hooks",
                        "later",
                        environment=environment,
                    )
                    run_stock_command(
                        endpoint, "wait-for", "-S", "release", environment=environment
                    )
                    output, errors = caller.communicate(timeout=0.9)
                    assert caller.returncode == 0, errors
                    outputs.append(output)
                finally:
                    if caller.poll() is None:
                        caller.kill()
                        caller.wait(timeout=0.9)
    facts = (
        'after-rename-session|-t ignored -t hooks "name #{session_name}"|'
        "name #{session_name}||hooks|ignored|hooks|||"
    )
    assert (
        outputs[0]
        == outputs[1]
        == (f"before:{facts}name hooks\nafter:{facts}later\nparent:|||||||||later\n").encode()
    )


# Owned stock servers and command clients establish real after-hook ordering.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_rename_after_hook_matches_stock_failure_groups(server: str, fixture: str) -> None:
    """Preserve primary effects, recursion suppression, and independent hook and caller groups."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]
    with (
        tmux_cxx.ServerConnection(server) as connection,
        hook_reference(server, binary) as reference,
    ):
        session = connection.create_session("hooks", "/bin/cat")
        for endpoint in (candidate, reference):
            run_stock_command(
                endpoint,
                "set-hook",
                "-t",
                "hooks",
                "after-rename-session",
                "rename-session -t primary inside; has-session -t missing; "
                "set-buffer -b skipped bad",
                environment=environment,
            )
            run_stock_command(
                endpoint,
                "set-hook",
                "-t",
                "hooks",
                "after-rename-session[7]",
                "set-buffer -b sibling survived",
                environment=environment,
            )
            result = subprocess.run(
                [
                    *endpoint,
                    "rename",
                    "-t",
                    "hooks",
                    "primary",
                    ";",
                    "set-buffer",
                    "-b",
                    "caller",
                    "survived",
                ],
                env=environment,
                capture_output=True,
                timeout=0.9,
                check=False,
            )
            assert result.returncode == 1, result
            assert result.stderr, result
        assert connection.sessions()[0].name == "inside"
        assert (
            run_stock_command(
                reference, "list-sessions", "-F", "#{session_name}", environment=environment
            )
            == b"inside\n"
        )
        for name in ("sibling", "caller"):
            assert connection.read_paste_buffer(name) == b"survived"
            assert (
                run_stock_command(reference, "show-buffer", "-b", name, environment=environment)
                == b"survived"
            )
        with pytest.raises(tmux_cxx.TmuxError):
            connection.read_paste_buffer("skipped")
        diagnostics = connection.hook_diagnostics()
        assert len(diagnostics.records) == 1 and diagnostics.discarded == 0
        failure = diagnostics.records[0]
        assert failure.hook == "after-rename-session" and failure.error.code == "not_found"
        assert isinstance(failure.subject, tmux_cxx.CommandHookSnapshot)
        assert failure.subject.name == "rename-session"
        assert failure.subject.arguments == [b"primary"]
        assert failure.subject.flags[0].name == "t"
        assert failure.subject.flags[0].values == [b"hooks"]
        connection.set_hook(
            tmux_cxx.SessionHooks(session.id),
            "after-rename-session",
            "set-buffer -b native-wrong bad",
        )
        connection.rename_session(session.id, "native")
        with pytest.raises(tmux_cxx.TmuxError):
            connection.read_paste_buffer("native-wrong")


@contextmanager
def hook_reference(server: str, binary: str) -> Generator[list[str]]:
    """Own a stock reference socket and persistent session for one bounded comparison."""
    socket = Path(server).with_name("hook-reference")
    assert not socket.exists()
    endpoint = [binary, "-f", "/dev/null", "-S", str(socket)]
    environment = stock_fixture_environment(binary)
    try:
        run_stock_command(
            endpoint, "new-session", "-d", "-s", "hooks", "/bin/cat", environment=environment
        )
        yield endpoint
    finally:
        if socket.exists():
            run_stock_command(endpoint, "kill-server", environment=environment)
        socket.unlink(missing_ok=True)


# Owned reference servers and repeated selection commands belong in the outer loop.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_window_after_hooks_preserve_lookup_and_execution_context(
    server: str, fixture: str
) -> None:
    """Match hook ownership and current targets across shared memberships and selection paths."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]
    with (
        tmux_cxx.ServerConnection(server) as connection,
        hook_reference(server, binary) as reference,
    ):
        target = connection.create_session("hooks", "/bin/cat")
        for endpoint in (candidate, reference):
            run_stock_command(
                endpoint, "new-window", "-d", "-t", "hooks:1", "/bin/cat", environment=environment
            )
            run_stock_command(
                endpoint, "new-session", "-d", "-s", "caller", "/bin/cat", environment=environment
            )
            run_stock_command(
                endpoint, "new-window", "-d", "-t", "caller:1", "/bin/cat", environment=environment
            )
            for owner in ("hooks", "caller"):
                run_stock_command(
                    endpoint,
                    "set-hook",
                    "-t",
                    owner,
                    "after-select-window",
                    f"display-message -p '{owner}-hook:#{{session_name}}:#{{window_index}}'",
                    environment=environment,
                )
        caller = next(session for session in connection.sessions() if session.name == "caller")
        connection.link_window(target.window, caller.id, 2)
        run_stock_command(
            reference, "link-window", "-s", "hooks:0", "-t", "caller:2", environment=environment
        )
        for selection, current in (
            (("select-window", "-t", "hooks:0"), "caller:2"),
            (("selectw", "-t", "hooks:1"), "hooks:1"),
            (("next", "-t", "hooks"), "hooks:1"),
            (("prev", "-t", "hooks"), "hooks:1"),
        ):
            outputs = []
            for endpoint in (candidate, reference):
                run_stock_command(
                    endpoint,
                    "select-window",
                    "-t",
                    "hooks:0",
                    ";",
                    "select-window",
                    "-t",
                    "caller:0",
                    environment=environment,
                )
                outputs.append(
                    run_stock_command(
                        endpoint,
                        "select-window",
                        "-t",
                        "caller:2",
                        ";",
                        *selection,
                        ";",
                        "display-message",
                        "-p",
                        "tail:#{session_name}:#{window_index}",
                        environment=environment,
                    )
                )
            assert (
                outputs[0]
                == outputs[1]
                == (f"caller-hook:caller:2\nhooks-hook:{current}\ntail:{current}\n".encode())
            ), (selection, outputs)
        for endpoint in (candidate, reference):
            failed = subprocess.run(
                [*endpoint, "select-window", "-t", "hooks:99"],
                env=environment,
                capture_output=True,
                timeout=0.9,
                check=False,
            )
            assert failed.returncode != 0 and not failed.stdout, failed


# Owned reference servers compare shared-window mutation and command context.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_window_rename_after_hook_preserves_membership_and_caller(
    server: str, fixture: str
) -> None:
    """Match target expansion, hook ownership, and caller defaults across linked windows."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]
    with (
        tmux_cxx.ServerConnection(server) as connection,
        hook_reference(server, binary) as reference,
    ):
        target = connection.create_session("hooks", "/bin/cat")
        for endpoint in (candidate, reference):
            run_stock_command(
                endpoint,
                "new-window",
                "-d",
                "-t",
                "hooks:4",
                "-n",
                "before",
                "/bin/cat",
                environment=environment,
            )
            run_stock_command(
                endpoint, "new-session", "-d", "-s", "caller", "/bin/cat", environment=environment
            )
        window = next(link.window for link in connection.window_links(target.id) if link.index == 4)
        caller = next(session for session in connection.sessions() if session.name == "caller")
        connection.link_window(window, caller.id, 7)
        run_stock_command(
            reference,
            "link-window",
            "-d",
            "-s",
            "hooks:4",
            "-t",
            "caller:7",
            environment=environment,
        )
        for endpoint in (candidate, reference):
            for owner in ("hooks", "caller"):
                run_stock_command(
                    endpoint,
                    "set-hook",
                    "-t",
                    owner,
                    "after-rename-window",
                    f"display-message -p '{owner}|#{{hook}}|#{{hook_argument_0}}|"
                    "#{hook_flag_t}|#{session_name}|#{window_index}|#{window_name}|"
                    "#{pane_index}|#{hook_window_name}'",
                    environment=environment,
                )
            output = run_stock_command(
                endpoint,
                "select-window",
                "-t",
                "caller:0",
                ";",
                "renamew",
                "-tignored",
                "-t",
                "hooks:4",
                "new #{session_name}-#{window_index}",
                ";",
                "display-message",
                "-p",
                "tail:#{session_name}:#{window_index}",
                environment=environment,
            )
            assert output == (
                b"hooks|after-rename-window|new #{session_name}-#{window_index}|"
                b"hooks:4|hooks|4|new hooks-4|0|\ntail:caller:0\n"
            )
            assert (
                run_stock_command(
                    endpoint,
                    "display-message",
                    "-p",
                    "-t",
                    "caller:7",
                    "#{window_name}",
                    environment=environment,
                )
                == b"new hooks-4\n"
            )
            failed = subprocess.run(
                [*endpoint, "rename-window", "-t", "hooks:99", "bad"],
                env=environment,
                capture_output=True,
                timeout=0.9,
                check=False,
            )
            assert failed.returncode != 0 and not failed.stdout, failed
        connection.set_hook(
            tmux_cxx.SessionHooks(target.id),
            "after-rename-window",
            "set-buffer -b native-wrong bad",
        )
        connection.rename_window(window, "native")
        with pytest.raises(tmux_cxx.TmuxError):
            connection.read_paste_buffer("native-wrong")


# Real reference servers and repeated command clients belong in the outer loop.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_hook_inspection_matches_stock_empty_sparse_and_quoted_bodies(
    server: str, fixture: str
) -> None:
    """Match both releases' array states, sparse ordering, command aliases, and argument quoting."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]
    with (
        tmux_cxx.ServerConnection(server) as connection,
        hook_reference(server, binary) as reference,
    ):
        connection.create_session("hooks", "/bin/cat")

        def compare(*arguments: str) -> bytes:
            """Require equal successful output from the candidate and this release's reference."""
            actual = run_stock_command(candidate, *arguments, environment=environment)
            expected = run_stock_command(reference, *arguments, environment=environment)
            assert actual == expected, (arguments, actual, expected)
            return actual

        assert compare("show-hooks", "-t", "hooks", "session-renamed") == b""
        for assignment in (
            ("session-renamed", ""),
            ("session-renamed", " "),
            ("session-renamed", "# empty body"),
            ("-a", "session-renamed", ""),
            ("-u", "session-renamed"),
            ("-a", "session-renamed", ""),
            ("session-renamed[7]", ""),
            ("-a", "session-renamed", "setb -b result 'two words'; wait-for -S inspected"),
            ("-a", "session-renamed[7]", "setb -b result replaced"),
            ("-u", "session-renamed[0]"),
            ("-u", "session-renamed[7]"),
        ):
            compare("set-hook", "-t", "hooks", *assignment)
            compare("show-hooks", "-t", "hooks", "session-renamed")
            compare("show-hooks", "-t", "hooks", "session-renamed[9]")
        for value in ("", "one two", "#value", "'\"", "a\\b", "~home", "café", ";"):
            literal = "'" + value.replace("'", "'\\''") + "'"
            compare("set-hook", "-t", "hooks", "session-renamed", f"setb -b result {literal}")
            compare("show-hooks", "-t", "hooks", "session-renamed")
        compare(
            "set-hook",
            "-t",
            "hooks",
            "session-renamed",
            "setb -b result '$HOME'; wait-for -S escaped-hook-done",
        )
        modern = (
            b'session-renamed[0] set-buffer -b result "\\$HOME" ; wait-for -S escaped-hook-done\n'
        )
        assert (
            run_stock_command(
                candidate, "show-hooks", "-t", "hooks", "session-renamed", environment=environment
            )
            == modern
        )
        expected = (
            modern.replace(b"\\$", b"\\\\$") if fixture == "TMUX_CXX_STOCK_CLIENT" else modern
        )
        assert (
            run_stock_command(
                reference, "show-hooks", "-t", "hooks", "session-renamed", environment=environment
            )
            == expected
        )
        compare("rename-session", "-t", "hooks", "escaped")
        compare("wait-for", "escaped-hook-done")
        assert connection.read_paste_buffer("result") == b"$HOME"
        assert (
            run_stock_command(reference, "show-buffer", "-b", "result", environment=environment)
            == b"$HOME"
        )


# Real reference servers establish session selection for shared window and pane identities.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_explicit_shared_hook_targets_use_recent_session(server: str, fixture: str) -> None:
    """Select the most recent session for explicit IDs while retaining implicit context."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]
    with (
        tmux_cxx.ServerConnection(server) as connection,
        hook_reference(server, binary) as reference,
    ):
        source = connection.create_session("hooks", "/bin/cat")
        for endpoint in (candidate, reference):
            identities = run_stock_command(
                endpoint,
                "display-message",
                "-p",
                "-t",
                "hooks",
                "#{window_id} #{pane_id}",
                environment=environment,
            ).split()
            with attached_control(endpoint, environment, "hooks") as control:
                assert control.stdin is not None and control.stdout is not None
                if endpoint is candidate:
                    recent = connection.create_session("recent", "/bin/cat")
                    connection.link_window(source.window, recent.id, 7)
                else:
                    for arguments in (
                        ("new-session", "-d", "-s", "recent", "/bin/cat"),
                        ("link-window", "-s", "hooks:0", "-t", "recent:7"),
                    ):
                        run_stock_command(endpoint, *arguments, environment=environment)

                def invoke(command: bytes) -> bytes:
                    """Await one command's completion through this attached client's context."""
                    assert control.stdin is not None and control.stdout is not None
                    control.stdin.write(command + b"\n")
                    control.stdin.flush()
                    output = read_control_until(control.stdout.fileno(), b"%end ")
                    assert b"%error " not in output, output
                    return output

                invoke(b"set-hook session-renamed 'setb -b owner current'")
                for identity in identities:
                    invoke(b"set-hook -t " + identity + b" session-renamed 'setb -b owner recent'")
                    expected = b"session-renamed[0] set-buffer -b owner recent\n"
                    assert expected in invoke(b"show-hooks -t " + identity + b" session-renamed")
                    assert (
                        run_stock_command(
                            endpoint,
                            "show-hooks",
                            "-t",
                            "recent",
                            "session-renamed",
                            environment=environment,
                        )
                        == expected
                    )
                    invoke(b"set-hook -ut " + identity + b" session-renamed")
                    assert (
                        run_stock_command(
                            endpoint,
                            "show-hooks",
                            "-t",
                            "recent",
                            "session-renamed",
                            environment=environment,
                        )
                        == b""
                    )
                    assert b"session-renamed[0] set-buffer -b owner current\n" in invoke(
                        b"show-hooks session-renamed"
                    )


# Independent reference processes establish the intentionally different failure effect.
@pytest.mark.slow
@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_hook_assignment_failure_preserves_the_declared_candidate_state(
    server: str, fixture: str
) -> None:
    """Expose atomic replacement and first-append differences without losing prior hook bodies."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    candidate = [binary, "-N", "-f", "/dev/null", "-S", server]
    with (
        tmux_cxx.ServerConnection(server) as connection,
        hook_reference(server, binary) as reference,
    ):
        connection.create_session("hooks", "/bin/cat")
        for endpoint in (candidate, reference):
            run_stock_command(
                endpoint,
                "set-hook",
                "-t",
                "hooks",
                "session-renamed",
                "setb retained",
                environment=environment,
            )
        for append in (False, True):
            if append:
                for endpoint in (candidate, reference):
                    run_stock_command(
                        endpoint,
                        "set-hook",
                        "-ut",
                        "hooks",
                        "session-renamed",
                        environment=environment,
                    )
            for endpoint in (candidate, reference):
                failed = subprocess.run(
                    [
                        *endpoint,
                        "set-hook",
                        "-at" if append else "-t",
                        "hooks",
                        "session-renamed",
                        "missing-hook-command",
                    ],
                    env=environment,
                    capture_output=True,
                    timeout=0.9,
                )
                assert failed.returncode != 0 and failed.stderr
            actual = run_stock_command(
                candidate, "show-hooks", "-t", "hooks", "session-renamed", environment=environment
            )
            assert actual == (b"" if append else b"session-renamed[0] set-buffer retained\n")
            assert (
                run_stock_command(
                    reference,
                    "show-hooks",
                    "-t",
                    "hooks",
                    "session-renamed",
                    environment=environment,
                )
                == b"session-renamed\n"
            )


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_stock_control_hook_assignment_uses_shared_native_event_operations(
    server: str, fixture: str
) -> None:
    """Resolve linked-window owners and observe hook effects assigned by a control client."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    endpoint = [binary, "-N", "-f", "/dev/null", "-S", server]
    with tmux_cxx.ServerConnection(server) as connection:
        session = connection.create_session("hooks", "/bin/cat")
        other = connection.create_session("linked", "/bin/cat")
        connection.link_window(session.window, other.id, 7)
        with attached_control(endpoint, environment, "hooks") as control:
            assert control.stdin is not None and control.stdout is not None
            control.stdin.write(
                b"set-hook -pt linked:7.0 window-renamed "
                b"'set-buffer -b hook-effect first; wait-for -S hook-done'\n"
            )
            control.stdin.flush()
            assigned = read_control_until(control.stdout.fileno(), b"%end ")
            assert b"%error " not in assigned
            connection.rename_window(session.window, "changed")
            connection.wait_for_signal("hook-done", 500)
            assert connection.read_paste_buffer("hook-effect") == b"first"
            shown = run_stock_command(
                endpoint,
                "show-hooks",
                "-t",
                f"@{session.window}",
                "window-renamed",
                environment=environment,
            )
            assert shown == (
                b"window-renamed[0] set-buffer -b hook-effect first ; wait-for -S hook-done\n"
            )
            client = connection.clients()[0]
            compatibility = connection.stock_client_compatibility(client.id)
            assert {"set-hook", "show-hooks"} <= set(compatibility.commands)
            assert "hook_assignments_validate_before_effects" in compatibility.quirks
            assert "pane_exit_keeps_surviving_zoom" in compatibility.quirks
            assert "hook_inspection_uses_modern_escaping" in compatibility.quirks
            assert connection.window_links(other.id)[1].window == session.window


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_waiting_hook_retains_its_body_while_other_clients_progress(
    server: str, server_process: OwnedServer, tmp_path: Path, fixture: str
) -> None:
    """Preserve suspended hook bodies across replacement and cancel pending reads on shutdown."""
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    endpoint = [binary, "-N", "-f", "/dev/null", "-S", server]
    configuration = tmp_path / "hook.conf"
    os.mkfifo(configuration, 0o600)
    with (
        tmux_cxx.ServerConnection(server) as connection,
        tmux_cxx.ServerConnection(server) as sibling,
    ):
        session = connection.create_session("hooks", "/bin/cat")
        connection.set_hook(
            tmux_cxx.SessionHooks(session.id),
            "session-renamed",
            f"source-file '{configuration}'; "
            "set-buffer -b retained original; has-session -t missing-hook-target",
        )
        connection.set_hook_member(
            tmux_cxx.SessionHooks(session.id), "session-renamed", 7, "wait-for -S retained-done"
        )
        with tmux_cxx.ServerConnection(server) as mutator:
            scope = tmux_cxx.NativeRequestScope()
            mutator.scoped_request(scope).rename_session(session.id, "first")
            scope.cancel()
            assert scope.effects() == tmux_cxx.NativeRequestEffects.REPORTED_SUCCESS
        with configuration_writer(configuration) as writer:
            assert sibling.sessions()[0].name == "first"
            assert sibling.hook_diagnostics().records == []
            sibling.set_paste_buffer("native-progress", b"ready")
            run_stock_command(
                endpoint,
                "set-hook",
                "-t",
                f"${session.id}",
                "session-renamed",
                "set-buffer -b replacement later; wait-for -S replacement-done",
                environment=environment,
            )
            run_stock_command(
                endpoint,
                "rename-session",
                "-t",
                f"${session.id}",
                "second",
                environment=environment,
            )
            assert sibling.sessions()[0].name == "second"
            assert connection.read_paste_buffer("native-progress") == b"ready"
            for name in ("retained", "replacement"):
                with pytest.raises(tmux_cxx.TmuxError) as pending:
                    sibling.read_paste_buffer(name)
                assert pending.value.code == "not_found"
            writer.communicate(input=b"set-buffer -b retained from-source\n", timeout=0.75)
            assert writer.returncode == 0
        connection.wait_for_signal("retained-done", 500)
        connection.wait_for_signal("replacement-done", 500)
        assert connection.read_paste_buffer("retained") == b"original"
        assert connection.read_paste_buffer("replacement") == b"later"
        diagnostics = connection.hook_diagnostics()
        assert len(diagnostics.records) == 1 and diagnostics.discarded == 0
        captured = diagnostics.records[0].subject
        assert isinstance(captured, tmux_cxx.SessionHookSubject)
        assert captured.name == "first"
        assert diagnostics.records[0].error.code == "not_found"
        connection.set_hook(
            tmux_cxx.SessionHooks(session.id),
            "session-renamed",
            f"source-file '{configuration}'; set-buffer -b forbidden after-shutdown",
        )
        connection.rename_session(session.id, "shutdown-pending")
        with configuration_writer(configuration) as writer:
            server_process.stop()
            _, error = writer.communicate(input=b"set-buffer never\n", timeout=0.75)
            assert writer.returncode != 0 and b"BrokenPipeError" in error
