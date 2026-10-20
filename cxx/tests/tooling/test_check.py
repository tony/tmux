"""Enforce check deadlines and complete analyzer compile coverage."""

import json
import os
import selectors
import shlex
import signal
import subprocess
import sys
from collections.abc import Iterator
from contextlib import suppress
from dataclasses import dataclass
from functools import partial
from pathlib import Path
from typing import Literal, TextIO

import pytest


@dataclass
class OwnedCheckChild:
    """Retain one real check subprocess and its controlled readiness arguments."""

    arguments: list[str]
    process: subprocess.Popen[str] | None = None
    worker: int | None = None

    def require_worker_exit(self) -> None:
        """Observe worker exit even when it belongs to a different process group."""
        assert self.worker is not None
        with selectors.DefaultSelector() as readiness:
            readiness.register(self.worker, selectors.EVENT_READ)
            assert readiness.select(timeout=0.15), "owned worker survived check cancellation"


@pytest.fixture(params=["one", "separate", "stubborn"])
def owned_check_child(
    monkeypatch: pytest.MonkeyPatch, request: pytest.FixtureRequest
) -> Iterator[OwnedCheckChild]:
    """Retain flushed-output readiness and release the owned child and pipes after each test."""
    monkeypatch.syspath_prepend(str(Path(__file__).resolve().parents[2] / "support"))
    from support import check

    ready_read, ready_write = os.pipe()
    control_read, control_write = os.pipe()
    real_popen = subprocess.Popen[str]
    script = (
        "import os, signal, sys\n"
        "os.write(1, b'fresh stdout\\n')\n"
        "os.write(2, b'fresh stderr\\n')\n"
        "if sys.argv[3] != 'one':\n"
        "    child = os.fork()\n"
        "    if child == 0:\n"
        "        os.setpgid(0, 0)\n"
        "        if sys.argv[3] == 'stubborn':\n"
        "            signal.signal(signal.SIGTERM, signal.SIG_IGN)\n"
        "        os.write(int(sys.argv[1]), str(os.getpid()).encode())\n"
        "else:\n"
        "    os.write(int(sys.argv[1]), str(os.getpid()).encode())\n"
        "os.read(int(sys.argv[2]), 1)\n"
    )
    owned = OwnedCheckChild(
        [sys.executable, "-c", script, str(ready_write), str(control_read), str(request.param)]
    )

    def start_ready_child(
        arguments: list[str],
        *,
        cwd: Path,
        env: dict[str, str],
        text: Literal[True],
        stdout: int | TextIO,
        stderr: int,
        start_new_session: bool,
    ) -> subprocess.Popen[str]:
        """Start a real child and observe flushed output before its communication timeout begins."""
        owned.process = real_popen(
            arguments,
            cwd=cwd,
            env=env,
            text=text,
            stdout=stdout,
            stderr=stderr,
            start_new_session=start_new_session,
            pass_fds=(ready_write, control_read),
        )
        with selectors.DefaultSelector() as readiness:
            readiness.register(ready_read, selectors.EVENT_READ)
            assert readiness.select(timeout=0.25), "child did not signal flushed output"
        owned.worker = os.pidfd_open(int(os.read(ready_read, 64)))
        return owned.process

    monkeypatch.setattr(check.subprocess, "Popen", start_ready_child)
    try:
        yield owned
    finally:
        if owned.process is not None and owned.process.poll() is None:
            os.killpg(owned.process.pid, signal.SIGKILL)
            owned.process.wait(timeout=0.15)
        if owned.worker is not None:
            with suppress(ProcessLookupError):
                signal.pidfd_send_signal(owned.worker, signal.SIGKILL)
            os.close(owned.worker)
        for descriptor in (ready_read, ready_write, control_read, control_write):
            os.close(descriptor)


def test_timeout_replaces_stale_report_and_reaps_child(
    monkeypatch: pytest.MonkeyPatch, tmp_path: Path, owned_check_child: OwnedCheckChild
) -> None:
    """Replace stale reports with flushed stdout and stderr when an owned child times out."""
    from support import check

    report = tmp_path / "current.log"
    report.write_text("stale success\n")

    def admitted_clock() -> float:
        """Keep startup within admission while the real communication deadline expires."""
        return 0.0

    monkeypatch.setattr(check.time, "perf_counter", admitted_clock)
    monkeypatch.setattr(check, "DEADLINE", 0.05)
    with pytest.raises(subprocess.TimeoutExpired):
        check.run(owned_check_child.arguments, report=report)
    assert owned_check_child.process is not None
    assert owned_check_child.process.returncode in (-signal.SIGTERM, -signal.SIGKILL)
    owned_check_child.require_worker_exit()
    assert report.read_text() == "fresh stdout\nfresh stderr\n"


def test_startup_consumes_deadline_before_communication(
    monkeypatch: pytest.MonkeyPatch, tmp_path: Path, owned_check_child: OwnedCheckChild
) -> None:
    """Reap a ready child whose startup exhausted the original deadline before communication."""
    from support import check

    def startup_clock() -> float:
        """Advance elapsed time after the real child starts and signals output readiness."""
        return 0.1 if owned_check_child.process is not None else 0.0

    monkeypatch.setattr(check.time, "perf_counter", startup_clock)
    monkeypatch.setattr(check, "DEADLINE", 0.05)
    report = tmp_path / "startup.log"
    with pytest.raises(RuntimeError, match="exhausted its time budget"):
        check.run(owned_check_child.arguments, report=report)
    assert owned_check_child.process is not None
    assert owned_check_child.process.returncode in (-signal.SIGTERM, -signal.SIGKILL)
    owned_check_child.require_worker_exit()
    assert report.read_text() == "fresh stdout\nfresh stderr\n"


def test_elapsed_budget_failure_is_recorded_in_gate_report(
    monkeypatch: pytest.MonkeyPatch, tmp_path: Path
) -> None:
    """Record failure when a successful check reaches the complete command's budget boundary."""
    monkeypatch.syspath_prepend(str(Path(__file__).resolve().parents[2] / "support"))
    from support import check

    elapsed = 0.0

    def command_clock() -> float:
        """Return the controlled command time without waiting for a real budget duration."""
        return elapsed

    def consume_budget() -> None:
        """Reach the native check's five-second boundary without invoking a native build."""
        nonlocal elapsed
        elapsed = 5.0

    monkeypatch.setattr(check, "ROOT", tmp_path)
    monkeypatch.setattr(check, "DEADLINE", float("inf"))
    monkeypatch.setattr(check, "native", consume_budget)
    monkeypatch.setattr(check.time, "perf_counter", command_clock)
    monkeypatch.setattr(sys, "argv", ["check.py", "native"])
    monkeypatch.chdir(tmp_path)
    with pytest.raises(RuntimeError, match="exceeded its 5-second budget"):
        check.main()
    report = json.loads((tmp_path / "_build/reports/check-native.json").read_text())
    assert report["passed"] is False
    assert report["seconds"] == report["budget_seconds"] == 5


def test_analysis_compile_targets_require_checked_objects(
    monkeypatch: pytest.MonkeyPatch, tmp_path: Path
) -> None:
    """Reject missing or bypassed analyzer edges for authored sources and cached headers."""
    root = Path(__file__).resolve().parents[2]
    monkeypatch.syspath_prepend(str(root / "support"))
    from support import check

    monkeypatch.setattr(check, "ROOT", tmp_path)
    build = tmp_path / "analysis build"
    analyzer = tmp_path / "LLVM tools/clang-tidy"
    first = tmp_path / "first source.cpp"
    second = build / "CMakeFiles/example.dir/cmake_pch.hxx.cxx"
    second.parent.mkdir(parents=True)
    first.write_text("int first();\n")
    second.write_text("int second();\n")
    records = [
        {"directory": str(build), "file": str(first), "output": "first.o"},
        {"directory": str(build), "file": str(second), "output": "cmake_pch.hxx.pch"},
    ]
    tidy = (
        f"--tidy={analyzer};--quiet;--config-file={tmp_path / '.clang-tidy'};"
        f"-p;{build};--extra-arg-before=--driver-mode=g++"
    )
    commands = "\n".join(
        shlex.join(
            [
                "cmake",
                "-E",
                "__run_co_compile",
                tidy,
                f"--source={source}",
                "--",
                "clang++",
                "-std=c++23",
                "-o",
                output,
                "-c",
                str(source),
            ]
        )
        for source, output in ((first, "first.o"), (second, "cmake_pch.hxx.pch"))
    )
    expected = {first, second}
    assert check.analysis_compile_targets(expected, records, commands, build, analyzer) == [
        "cmake_pch.hxx.pch",
        "first.o",
    ]
    rejected = (
        "",
        commands.splitlines()[0],
        commands.replace("cmake_pch.hxx.pch", "unrelated.o"),
        commands.replace("--tidy=", "--unused-tidy="),
        commands.replace("__run_co_compile", "echo"),
        commands.replace(";--quiet;", ";--quiet;-checks=-*;"),
        commands.replace(str(analyzer), str(tmp_path / "other-analyzer")),
    )
    for command in rejected:
        with pytest.raises(RuntimeError, match=r"analysis.*compile"):
            check.analysis_compile_targets(expected, records, command, build, analyzer)
    with pytest.raises(RuntimeError, match=r"analysis.*compile"):
        check.analysis_compile_targets(expected, records[:1], commands, build, analyzer)
    with pytest.raises(RuntimeError, match=r"analysis.*compile"):
        check.analysis_compile_targets(set(), records, commands, build, analyzer)


def test_analysis_headers_preserve_authored_diagnostics(
    monkeypatch: pytest.MonkeyPatch, tmp_path: Path
) -> None:
    """Discover consumed caches independently of their records and reject suppressed headers."""
    monkeypatch.syspath_prepend(str(Path(__file__).resolve().parents[2] / "support"))
    from support import check

    build = tmp_path / "analysis build"
    wrapper = build / "CMakeFiles/example.dir/cmake_pch.hxx"
    wrapper.parent.mkdir(parents=True)
    wrapper.write_text("#include <example.hpp>\n")
    record = {
        "directory": str(build),
        "file": str(tmp_path / "example.cpp"),
        "command": shlex.join(
            [
                "clang++",
                "-Xclang",
                "-include-pch",
                "-Xclang",
                str(wrapper.with_suffix(".hxx.pch")),
                "-Xclang",
                "-include",
                "-Xclang",
                str(wrapper),
                "-c",
                str(tmp_path / "example.cpp"),
            ]
        ),
    }
    assert check.analysis_header_sources([record], build) == {wrapper.with_suffix(".hxx.cxx")}
    wrapper.write_text("#pragma clang system_header\n#include <example.hpp>\n")
    with pytest.raises(RuntimeError, match=r"header.*diagnostics"):
        check.analysis_header_sources([record], build)
    wrapper.unlink()
    with pytest.raises(RuntimeError, match="header"):
        check.analysis_header_sources([record], build)


def test_analysis_failure_removes_prior_completion(
    monkeypatch: pytest.MonkeyPatch, tmp_path: Path
) -> None:
    """Remove an older success before a real failed configure can leave misleading evidence."""
    root = Path(__file__).resolve().parents[2]
    monkeypatch.syspath_prepend(str(root / "support"))
    from support import check

    executable = tmp_path / ".venv/bin/cmake"
    executable.parent.mkdir(parents=True)
    executable.symlink_to(root / ".venv/bin/cmake")
    report = tmp_path / "_build/reports/analysis-completion.json"
    report.parent.mkdir(parents=True)
    report.write_text('{"expected": 432, "completed": 432}\n')
    monkeypatch.setattr(check, "ROOT", tmp_path)
    monkeypatch.setattr(check, "DEADLINE", check.time.perf_counter() + 0.9)
    monkeypatch.setattr(check, "run", partial(check.run, cwd=tmp_path))
    monkeypatch.chdir(tmp_path)
    with pytest.raises(RuntimeError, match="check failed"):
        check.analysis()
    assert not report.exists()
