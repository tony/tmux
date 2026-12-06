"""Measure hook storage and execution against owned tmux reference servers."""

import hashlib
import json
import os
import selectors
import subprocess
import sys
import tempfile
import time
from pathlib import Path


class ReferenceServer:
    """Own one stock server and record command results without touching user sockets."""

    def __init__(self, root: Path, release: str, directory: Path) -> None:
        """Select the pinned executable and its isolated runtime environment."""
        self.binary = root / f"_build/fixtures/tmux-{release}/bin/tmux"
        self.release = release
        self.endpoint = [str(self.binary), "-f", "/dev/null", "-S", str(directory / "socket")]
        self.environment = {
            key: value
            for key, value in os.environ.items()
            if key in {"PATH", "LANG", "LC_ALL", "TERM"}
        }
        if release == "3.4":
            self.environment["LD_LIBRARY_PATH"] = str(
                root / "_build/tools/tmux_fixture_runtime/usr/lib/x86_64-linux-gnu"
            )
        self.records: list[dict[str, object]] = []
        self.pidfd: int | None = None

    def command(self, *arguments: str, success: bool = True) -> subprocess.CompletedProcess[str]:
        """Record a bounded client exchange and require the requested exit classification."""
        result = subprocess.run(
            [*self.endpoint, *arguments],
            env=self.environment,
            capture_output=True,
            text=True,
            timeout=0.75,
        )
        self.records.append(
            {
                "arguments": arguments,
                "exit": result.returncode,
                "stdout": result.stdout,
                "stderr": result.stderr,
            }
        )
        assert (result.returncode == 0) == success, self.records[-1]
        return result

    def __enter__(self) -> "ReferenceServer":
        """Start one persistent session and retain the exact daemon's exit descriptor."""
        self.command("new-session", "-d", "-s", "base", "-n", "first", "/bin/cat")
        self.pidfd = os.pidfd_open(int(self.command("display-message", "-p", "#{pid}").stdout))
        return self

    def __exit__(self, *_: object) -> None:
        """Stop only this server and require process exit through descriptor readiness."""
        try:
            self.command("kill-server")
            if self.pidfd is not None:
                with selectors.DefaultSelector() as readiness:
                    readiness.register(self.pidfd, selectors.EVENT_READ)
                    assert readiness.select(0.75), "owned server did not exit"
        finally:
            if self.pidfd is not None:
                os.close(self.pidfd)

    def fire(self, name: str, target: str = "base") -> str:
        """Complete an explicit hook and its caller before returning printed markers."""
        return self.command(
            "set-hook", "-R", "-t", target, name, ";", "display-message", "-p", "caller"
        ).stdout

    def buffers(self) -> list[str]:
        """Read sorted buffer names after operation-specific completion evidence."""
        return sorted(self.command("list-buffers", "-F", "#{buffer_name}").stdout.splitlines())


def arrays(server: ReferenceServer, _: Path) -> dict[str, object]:
    """Measure numeric ordering, inherited replacement, sparse append, and empty shadowing."""
    for index in (5, 2):
        server.command(
            "set-hook", "-g", f"session-renamed[{index}]", f"display-message -p global-{index}"
        )
    inherited = server.fire("session-renamed")
    server.command("set-hook", "-t", "base", "session-renamed[5]", "display-message -p local-5")
    server.command("set-hook", "-t", "base", "session-renamed[2]", "display-message -p local-2")
    server.command("set-hook", "-a", "-t", "base", "session-renamed", "display-message -p local-0")
    server.command(
        "set-hook", "-a", "-t", "base", "session-renamed[2]", "display-message -p replaced-2"
    )
    local = server.fire("session-renamed")
    server.command("set-hook", "-t", "base", "session-renamed", "")
    empty = server.fire("session-renamed")
    server.command("set-hook", "-u", "-t", "base", "session-renamed")
    revealed = server.fire("session-renamed")
    assert inherited == revealed == "global-2\nglobal-5\ncaller\n"
    assert local == "local-0\nreplaced-2\nlocal-5\ncaller\n"
    assert empty == "caller\n"
    return {"inherited": inherited, "local": local, "empty": empty, "revealed": revealed}


def failed_assignments(server: ReferenceServer, _: Path) -> dict[str, object]:
    """Distinguish destructive whole-array parsing from preserved indexed replacement."""
    server.command("set-hook", "-g", "session-renamed", "display-message -p global")
    server.command("set-hook", "-t", "base", "session-renamed", "display-message -p original")
    server.command(
        "set-hook", "-t", "base", "session-renamed[0]", "unknown-hook-command", success=False
    )
    indexed = server.fire("session-renamed")
    server.command(
        "set-hook", "-t", "base", "session-renamed", "unknown-hook-command", success=False
    )
    replaced = server.fire("session-renamed")
    server.command("set-hook", "-u", "-t", "base", "session-renamed")
    server.command(
        "set-hook", "-a", "-t", "base", "session-renamed", "unknown-hook-command", success=False
    )
    appended = server.fire("session-renamed")
    assert indexed == "original\ncaller\n"
    assert replaced == appended == "caller\n"
    return {
        "indexed_failure": indexed,
        "replacement_failure": replaced,
        "first_append_failure": appended,
    }


def empty_member(server: ReferenceServer, _: Path) -> dict[str, object]:
    """Keep an explicitly empty indexed command distinct from an empty hook array."""
    server.command("set-hook", "-t", "base", "session-renamed[0]", "")
    server.command("set-hook", "-a", "-t", "base", "session-renamed", "display-message -p appended")
    members = server.command("show-hooks", "-t", "base", "session-renamed").stdout
    assert "session-renamed[0]" in members and "session-renamed[1]" in members
    server.command("set-hook", "-u", "-t", "base", "session-renamed[0]")
    server.command("set-hook", "-a", "-t", "base", "session-renamed", "display-message -p filled")
    fired = server.fire("session-renamed")
    assert fired == "filled\nappended\ncaller\n"
    return {"empty_index_retained": members, "hole_reused": fired}


def waiting_selection(server: ReferenceServer, directory: Path) -> dict[str, object]:
    """Replace an after-hook while its parent's FIFO read remains suspended."""
    fifo = directory / "input"
    os.mkfifo(fifo)
    server.command("set-hook", "-g", "after-load-buffer", "display-message -p original")
    writer_code = "import os,sys; f=os.open(sys.argv[1],os.O_WRONLY); print('R',flush=True); data=sys.stdin.buffer.read(); os.write(f,data); os.close(f)"
    with subprocess.Popen(
        [sys.executable, "-c", writer_code, str(fifo)],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    ) as writer:
        with subprocess.Popen(
            [
                *server.endpoint,
                "load-buffer",
                "-b",
                "loaded",
                str(fifo),
                ";",
                "display-message",
                "-p",
                "caller",
            ],
            env=server.environment,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        ) as caller:
            try:
                assert writer.stdout is not None
                with selectors.DefaultSelector() as readiness:
                    readiness.register(writer.stdout, selectors.EVENT_READ)
                    assert readiness.select(0.75), "load-buffer did not open its FIFO"
                    assert writer.stdout.readline() == b"R\n"
                assert caller.poll() is None
                server.command(
                    "set-hook", "-g", "after-load-buffer", "display-message -p replacement"
                )
                writer.communicate(b"payload", timeout=0.75)
                output, errors = caller.communicate(timeout=0.75)
                assert writer.returncode == caller.returncode == 0, errors
                assert output == b"original\ncaller\n", (output, errors)
                assert server.command("show-buffer", "-b", "loaded").stdout == "payload"
                return {
                    "waiting_after_hook": output.decode(),
                    "independent_assignment_completed": True,
                }
            finally:
                for process in (caller, writer):
                    if process.poll() is None:
                        process.kill()
                        process.wait(timeout=0.15)


def event_selection(server: ReferenceServer, _: Path) -> dict[str, object]:
    """Change an assignment after mutation but before server-queue event delivery."""
    server.command(
        "set-hook", "-g", "session-renamed", "set-buffer -b original yes; wait-for -S delivered"
    )
    server.command(
        "rename-session",
        "-t",
        "base",
        "changed",
        ";",
        "set-hook",
        "-g",
        "session-renamed",
        "set-buffer -b replacement yes; wait-for -S delivered",
        ";",
        "wait-for",
        "delivered",
    )
    names = server.buffers()
    assert names == ["replacement"]
    return {"event_delivery_assignment": names}


def command_hook_events(server: ReferenceServer, _: Path) -> dict[str, object]:
    """Prove client-queue hook mutations still admit later state-event hooks."""
    server.command(
        "set-hook", "-g", "window-renamed", "set-buffer -b event yes; wait-for -S delivered"
    )
    server.command("set-hook", "-g", "after-rename-window", "set-buffer -b automatic no")
    server.command(
        "set-hook", "-g", "after-rename-session", "rename-window -t changed:0 from-command-hook"
    )
    server.command("rename-session", "-t", "base", "changed", ";", "wait-for", "delivered")
    names = server.buffers()
    assert names == ["event"]
    return {"client_queue_hook_effects": names}


def event_hook_suppression(server: ReferenceServer, _: Path) -> dict[str, object]:
    """Prove server-queue hooks suppress generated events while explicit firing remains available."""
    server.command("set-hook", "-g", "window-renamed", "set-buffer -b event no")
    server.command("set-hook", "-g", "after-rename-window", "set-buffer -b automatic no")
    server.command("set-hook", "-g", "after-set-buffer", "set-buffer -b explicit yes")
    server.command(
        "set-hook",
        "-g",
        "session-renamed",
        "rename-window -t changed:0 from-event-hook; set-hook -R after-set-buffer; wait-for -S delivered",
    )
    server.command("rename-session", "-t", "base", "changed", ";", "wait-for", "delivered")
    names = server.buffers()
    assert names == ["explicit"]
    assert (
        server.command("display-message", "-p", "-t", "changed:0", "#{window_name}").stdout
        == "from-event-hook\n"
    )
    return {"server_queue_hook_effects": names}


def hook_failure(server: ReferenceServer, _: Path) -> dict[str, object]:
    """Keep a failed member's suffix separate from later members and the parent caller."""
    server.command(
        "set-hook",
        "-g",
        "after-rename-session[0]",
        "set-buffer -b first yes; has-session -t absent; set-buffer -b skipped no",
    )
    server.command("set-hook", "-g", "after-rename-session[1]", "set-buffer -b second yes")
    result = server.command(
        "rename-session",
        "-t",
        "base",
        "changed",
        ";",
        "set-buffer",
        "-b",
        "caller",
        "yes",
        success=False,
    )
    names = server.buffers()
    assert names == ["caller", "first", "second"]
    assert server.command("list-sessions", "-F", "#{session_name}").stdout == "changed\n"
    return {"remaining_effects": names, "exit": result.returncode, "stderr": result.stderr}


def dead_target(server: ReferenceServer, _: Path) -> dict[str, object]:
    """Capture the closed session name while resolving execution against a surviving session."""
    server.command("new-session", "-d", "-s", "survivor", "/bin/cat")
    server.command(
        "set-hook",
        "-g",
        "session-closed",
        "set-option -gF @facts '#{hook_session_name}|#{session_name}'; wait-for -S delivered",
    )
    server.command(
        "set-hook",
        "-t",
        "base",
        "session-closed",
        "set-buffer -b dead-local no; wait-for -S delivered",
    )
    server.command("kill-session", "-t", "base", ";", "wait-for", "delivered")
    facts = server.command("show-options", "-gv", "@facts").stdout
    assert facts == "base|survivor\n"
    assert server.buffers() == []
    return {"captured_name_and_live_target": facts}


def linked_scopes(server: ReferenceServer, _: Path) -> dict[str, object]:
    """Resolve pane and shared-window hook owners through either session membership."""
    server.command("new-session", "-d", "-s", "other", "/bin/cat")
    server.command("link-window", "-s", "base:0", "-t", "other:9")
    server.command("set-hook", "-gw", "pane-mode-changed", "display-message -p global-window")
    server.command(
        "set-hook", "-w", "-t", "base:0", "pane-mode-changed", "display-message -p shared-window"
    )
    server.command("set-hook", "-p", "-t", "base:0", "pane-mode-changed", "display-message -p pane")
    pane = server.fire("pane-mode-changed", "other:9")
    server.command("set-hook", "-up", "-t", "other:9", "pane-mode-changed")
    window = server.fire("pane-mode-changed", "base:0")
    server.command("set-hook", "-uw", "-t", "other:9", "pane-mode-changed")
    inherited = server.fire("pane-mode-changed", "base:0")
    assert pane == "pane\ncaller\n"
    assert window == "shared-window\ncaller\n"
    assert inherited == "global-window\ncaller\n"
    return {"pane": pane, "window": window, "inherited": inherited}


def declared_scopes(server: ReferenceServer, _: Path) -> dict[str, object]:
    """Verify built-in scope precedence despite conflicting flags and linked session memberships."""
    server.command("new-session", "-d", "-s", "other", "/bin/cat")
    server.command("link-window", "-s", "base:0", "-t", "other:9")
    observations = {}
    for name, flags, local, fallback in (
        ("session-renamed", "-w", "local-session", "global-session"),
        ("window-renamed", "-p", "local-window", "global-window"),
        ("pane-mode-changed", "-gp", "local-pane", "global-pane-default"),
    ):
        server.command("set-hook", "-g", name, f"display-message -p {fallback}")
        server.command("set-hook", flags, "-t", "base:0", name, f"display-message -p {local}")
        original = server.fire(name, "base:0")
        linked = server.fire(name, "other:9")
        other = server.fire(name, "other:0")
        assert original == f"{local}\ncaller\n"
        assert linked == f"{fallback if name == 'session-renamed' else local}\ncaller\n"
        assert other == f"{fallback}\ncaller\n"
        observations[name] = {
            "flags": flags,
            "original": original,
            "linked": linked,
            "other": other,
        }
    return observations


def member_context(server: ReferenceServer, _: Path) -> dict[str, object]:
    """Observe target changes shared by hook members while the caller retains its own context."""
    server.command("new-window", "-d", "-t", "base:1", "-n", "second", "/bin/cat")
    observations = []
    for failing in (False, True):
        server.command("select-window", "-t", "base:1")
        body = "select-window -t base:1"
        if failing:
            body += " ; has-session -t absent ; display-message -p discarded"
        server.command("set-hook", "-t", "base", "session-renamed[0]", body)
        server.command(
            "set-hook", "-t", "base", "session-renamed[1]", "display-message -p '#{window_name}'"
        )
        result = server.command(
            "select-window",
            "-t",
            "base:0",
            ";",
            "set-hook",
            "-R",
            "-t",
            "base:0",
            "session-renamed",
            ";",
            "display-message",
            "-p",
            "#{window_name}",
            success=not failing,
        )
        assert result.stdout == "second\nfirst\n", result.stdout
        observations.append({"first_member_fails": failing, "member_then_caller": result.stdout})
    return {"shared_member_context": observations}


def command_error(server: ReferenceServer, _: Path) -> dict[str, object]:
    """Distinguish the newer execution-error hook from parse diagnostics and pruned caller commands."""
    supported = server.release == "3.7"
    server.command(
        "set-hook", "-g", "command-error", "set-buffer -b error-hook yes", success=supported
    )
    server.command(
        "has-session", "-t", "absent", ";", "set-buffer", "-b", "caller", "no", success=False
    )
    runtime = server.buffers()
    assert runtime == (["error-hook"] if supported else [])
    if supported:
        server.command("delete-buffer", "-b", "error-hook")
    server.command("unknown-command", ";", "set-buffer", "-b", "caller", "no", success=False)
    parsing = server.buffers()
    assert parsing == []
    return {"supported": supported, "runtime_failure": runtime, "parse_failure": parsing}


def main() -> None:
    """Retain exact commands, executable hashes, timings, and assertions for both reference releases."""
    root = Path.cwd()
    assert sys.argv[1:] in ([], ["--scopes-only"]), "expected optional --scopes-only"
    scopes_only = sys.argv[1:] == ["--scopes-only"]
    output = Path(__file__).with_name(
        "hook-scope-reference.json" if scopes_only else "hook-reference.json"
    )
    cases = (
        arrays,
        failed_assignments,
        empty_member,
        waiting_selection,
        event_selection,
        command_hook_events,
        event_hook_suppression,
        hook_failure,
        dead_target,
        linked_scopes,
        declared_scopes,
        member_context,
        command_error,
    )
    if scopes_only:
        cases = (declared_scopes,)
    results = []
    started = time.monotonic()
    for release in ("3.4", "3.7"):
        for case in cases:
            with tempfile.TemporaryDirectory(
                prefix="h-", dir=root / "_build/hook-execution"
            ) as temporary:
                directory = Path(temporary)
                with ReferenceServer(root, release, directory) as server:
                    measured = case(server, directory)
                result = {
                    "release": release,
                    "case": case.__name__,
                    "binary_sha256": hashlib.sha256(server.binary.read_bytes()).hexdigest(),
                    "observations": measured,
                    "commands": server.records,
                }
                results.append(result)
                print(
                    json.dumps(
                        {"release": release, "case": case.__name__, "observations": measured}
                    ),
                    flush=True,
                )
    source = Path(__file__).read_text()
    output.write_text(
        json.dumps(
            {
                "cases": results,
                "seconds": time.monotonic() - started,
                "probe_sha256": hashlib.sha256(source.encode()).hexdigest(),
                "probe_source": source,
            },
            indent=2,
        )
        + "\n"
    )
    print(f"PASS: {len(results)} hook reference cases; owned servers exited; no sleeps or retries")


if __name__ == "__main__":
    main()
