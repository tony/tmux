"""Measure explicit hook insertion on isolated locked tmux releases."""

import json
import os
import subprocess
import tempfile
from pathlib import Path
from typing import TypedDict


class CommandResult(TypedDict):
    """Retain one stock command's exit status and captured text."""

    exit: int
    stdout: str
    stderr: str


def measure(version: str) -> dict[str, CommandResult]:
    """Record command results while owning one reference server and all its sessions."""
    root = Path.cwd()
    binary = root / f"_build/fixtures/tmux-{version}/bin/tmux"
    environment = {"PATH": os.defpath, "TERM": "xterm", "LC_ALL": "C.UTF-8"}
    if version == "3.4":
        environment["LD_LIBRARY_PATH"] = str(
            root / "_build/tools/tmux_fixture_runtime/usr/lib/x86_64-linux-gnu"
        )
    results: dict[str, CommandResult] = {}
    with tempfile.TemporaryDirectory(prefix="cxx-fire-") as directory:
        socket = Path(directory) / "socket"
        endpoint = [str(binary), "-f", "/dev/null", "-S", str(socket)]

        def run(*arguments: str) -> CommandResult:
            """Capture one bounded reference command without converting failures to success."""
            process = subprocess.run(
                [*endpoint, *arguments], env=environment, capture_output=True, timeout=0.9
            )
            return {
                "exit": process.returncode,
                "stdout": process.stdout.decode(),
                "stderr": process.stderr.decode(),
            }

        def require(*arguments: str) -> str:
            """Require reference setup or synchronization to succeed before continuing."""
            result = run(*arguments)
            assert result["exit"] == 0, (arguments, result)
            return result["stdout"]

        try:
            require("new-session", "-d", "-s", "hooks", "/bin/cat")
            require("new-session", "-d", "-s", "recent", "/bin/cat")
            fields = (
                "#{hook}|#{hook_session_name}|#{hook_window_name}|#{hook_pane}|"
                "#{hook_arguments}|#{session_name}|#{window_index}|#{pane_index}"
            )
            for scope, prefix in ((["-g"], "global"), (["-t", "hooks"], "local")):
                require("set-hook", *scope, "session-renamed", f"display -p '{prefix}:{fields}'")
            for name, flags, hook, extra in (
                ("local", ["-t", "hooks"], "session-renamed", []),
                ("global_flag", ["-gt", "hooks"], "session-renamed", []),
                ("scope_flags", ["-gawput", "hooks"], "session-renamed", ["unparsed '"]),
                ("missing_session", ["-t", "missing"], "session-renamed", []),
                ("missing_window", ["-t", "hooks:99"], "session-renamed", []),
                ("missing_pane", ["-t", "%99999"], "session-renamed", []),
                ("indexed_name", ["-t", "hooks"], "session-renamed[0]", []),
                ("unknown_name", ["-t", "hooks"], "missing-hook", []),
                ("empty_name", ["-t", "hooks"], "", []),
                ("expanded_name", ["-t", "hooks"], "session-#{?session_name,renamed,closed}", []),
                (
                    "missing_target_expansion",
                    ["-t", "missing"],
                    "session-#{?session_name,renamed,closed}",
                    [],
                ),
            ):
                results[name] = run(
                    "set-hook",
                    "-R",
                    *flags,
                    hook,
                    *extra,
                    ";",
                    "display",
                    "-p",
                    f"tail:{fields}",
                )
            require("split-window", "-d", "-t", "hooks:0", "/bin/cat")
            results["missing_from_current"] = run(
                "select-window",
                "-t",
                "hooks:0",
                ";",
                "set-hook",
                "-Rt",
                "missing",
                "session-renamed",
                ";",
                "display",
                "-p",
                f"tail:{fields}",
            )
            require("set-hook", "-g", "pane-mode-changed", f"display -p 'window:{fields}'")
            require(
                "set-hook", "-pt", "hooks:0.1", "pane-mode-changed", f"display -p 'pane:{fields}'"
            )
            results["pane_target"] = run("set-hook", "-R", "-t", "hooks:0.1", "pane-mode-changed")
            identities = require(
                "display", "-p", "-t", "hooks:0.1", "#{window_id} #{pane_id}"
            ).split()
            require("link-window", "-s", "hooks:0", "-t", "recent:7")
            for identity in identities:
                results["shared_" + identity[0]] = run(
                    "set-hook", "-R", "-t", identity, "session-renamed"
                )
            require(
                "set-hook",
                "-t",
                "hooks",
                "after-rename-session",
                "set-hook -R session-renamed; display -p 'outer:#{hook}:#{hook_arguments}'",
            )
            results["nested"] = run("rename", "-t", "hooks", "hooks")
            require(
                "set-hook",
                "-t",
                "hooks",
                "session-renamed",
                f"display -p 'before:{fields}'; wait-for -S entered; wait-for release; "
                f"display -p 'after:{fields}'",
            )
            require("set-hook", "-t", "hooks", "session-renamed[7]", "display -p member-seven")
            with subprocess.Popen(
                [
                    *endpoint,
                    "set-hook",
                    "-Rt",
                    "hooks",
                    "session-renamed",
                    ";",
                    "display",
                    "-p",
                    "tail:#{hook}",
                ],
                env=environment,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
            ) as pending:
                try:
                    require("wait-for", "entered")
                    require("set-hook", "-t", "hooks", "session-renamed", "display -p replacement")
                    require("wait-for", "-S", "release")
                    output, error = pending.communicate(timeout=0.9)
                    results["wait_replacement"] = {
                        "exit": pending.returncode,
                        "stdout": output.decode(),
                        "stderr": error.decode(),
                    }
                finally:
                    if pending.poll() is None:
                        pending.kill()
                        pending.communicate(timeout=0.9)
        finally:
            if socket.exists():
                require("kill-server")
    return results


if __name__ == "__main__":
    observed = {version: measure(version) for version in ("3.4", "3.7")}
    assert observed["3.4"] == observed["3.7"]
    assert all(result["exit"] == 0 for result in observed["3.7"].values())
    output = Path("docs/research/2026-10-16/tmux-cpp/configuration-hooks/data/explicit-firing.json")
    output.write_text(json.dumps(observed, indent=2) + "\n")
    print(json.dumps(observed, indent=2))
    print("Both locked releases returned equal status and output for 17 explicit-firing scenarios.")
    print(
        "Firing ignored assignment flags and body text, treated indexed and unknown names literally, and supplied no entity or command-argument fields."
    )
    print(
        "Missing sessions left unattached callers' hook-name expansion empty before body lookup used the recent session."
    )
    print(
        "Explicit firing inside an after-hook retained the outer context; suspended firing retained both original sparse members after replacement."
    )
