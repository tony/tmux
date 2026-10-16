"""Enforce check deadlines and exact analyzer completion evidence."""

import json
import os
import selectors
import shlex
import signal
import subprocess
import sys
from collections.abc import Iterator
from dataclasses import dataclass
from pathlib import Path
from typing import Literal, TextIO

import pytest


@dataclass
class OwnedCheckChild:
    """Retain one real check subprocess and its controlled readiness arguments."""

    arguments: list[str]
    process: subprocess.Popen[str] | None = None


@pytest.fixture
def owned_check_child(monkeypatch: pytest.MonkeyPatch) -> Iterator[OwnedCheckChild]:
    """Retain flushed-output readiness and release the owned child and pipes after each test."""
    monkeypatch.syspath_prepend(str(Path(__file__).resolve().parents[2] / "support"))
    from support import check

    ready_read, ready_write = os.pipe()
    control_read, control_write = os.pipe()
    real_popen = subprocess.Popen[str]
    script = (
        "import os, sys\n"
        "os.write(1, b'fresh stdout\\n')\n"
        "os.write(2, b'fresh stderr\\n')\n"
        "os.write(int(sys.argv[1]), b'R')\n"
        "os.read(int(sys.argv[2]), 1)\n"
    )
    owned = OwnedCheckChild([sys.executable, "-c", script, str(ready_write), str(control_read)])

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
        assert os.read(ready_read, 1) == b"R"
        return owned.process

    monkeypatch.setattr(check.subprocess, "Popen", start_ready_child)
    try:
        yield owned
    finally:
        if owned.process is not None and owned.process.poll() is None:
            os.killpg(owned.process.pid, signal.SIGKILL)
            owned.process.wait(timeout=0.15)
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
    assert owned_check_child.process.returncode == -signal.SIGKILL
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
    assert owned_check_child.process.returncode == -signal.SIGKILL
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


def test_analysis_completions_require_exact_sources(
    monkeypatch: pytest.MonkeyPatch, tmp_path: Path
) -> None:
    """Accept completed files in arbitrary order with exact quoted analyzer commands."""
    monkeypatch.syspath_prepend(str(Path(__file__).resolve().parents[2] / "support"))
    from support import check

    sources = {tmp_path / "first source's.cpp", tmp_path / "second.cpp"}
    command = [
        str(tmp_path / "LLVM tools/clang-tidy"),
        f"-p={tmp_path / 'analysis build'}",
        "-quiet",
        f"--config-file={tmp_path / '.clang-tidy'}",
    ]
    output = "Running clang-tidy in 2 threads for 2 files ...\n"
    for ordinal, source in enumerate(sorted(sources, reverse=True), 1):
        output += f"[{ordinal: >2}/2][0.1s] {shlex.join([*command, str(source)])}\n"
        output += "nonfatal analyzer diagnostics\n"
    assert check.verify_analysis_completions(output, sources, command) == sources


def test_analysis_completions_reject_incomplete_or_inconsistent_runs(
    monkeypatch: pytest.MonkeyPatch, tmp_path: Path
) -> None:
    """Reject empty, interrupted, duplicated, foreign, or weakened completion evidence."""
    monkeypatch.syspath_prepend(str(Path(__file__).resolve().parents[2] / "support"))
    from support import check

    first, second = tmp_path / "first.cpp", tmp_path / "second.cpp"
    sources = {first, second}
    command = [
        str(tmp_path / "clang-tidy"),
        f"-p={tmp_path}",
        "-quiet",
        "--config-file=.clang-tidy",
    ]
    first_record = f"[1/2][0.1s] {shlex.join([*command, str(first)])}\n"
    second_record = f"[2/2][0.2s] {shlex.join([*command, str(second)])}\n"
    valid = first_record + second_record
    rejected = {
        "zero selection": "Running clang-tidy in 2 threads for 0 files ...\n",
        "truncated run": first_record,
        "duplicate source": first_record
        + second_record.replace(str(second), str(tmp_path / "nested/../first.cpp")),
        "unexpected source": valid.replace(str(second), str(tmp_path / "foreign.cpp")),
        "inconsistent total": valid.replace("[1/2]", "[1/3]"),
        "inconsistent ordinal": valid.replace("[2/2]", "[1/2]"),
        "wrong analyzer": valid.replace(command[0], str(tmp_path / "other-clang-tidy")),
        "weakened flags": valid.replace("-quiet", "-quiet -checks=-*"),
        "extra source": valid.replace(str(second), f"{second} {tmp_path / 'foreign.cpp'}"),
        "malformed quoting": first_record + "[2/2][0.2s] 'unterminated\n",
        "truncated record": first_record + "[2/2][0.2s]\n",
    }
    for output in rejected.values():
        with pytest.raises(RuntimeError, match="analysis completion"):
            check.verify_analysis_completions(output, sources, command)
    with pytest.raises(RuntimeError, match="analysis completion"):
        check.verify_analysis_completions("", set(), command)


@pytest.mark.parametrize("fails", [False, True])
def test_analysis_scheduler_preserves_every_result(
    monkeypatch: pytest.MonkeyPatch, tmp_path: Path, fails: bool
) -> None:
    """Preserve analysis order and complete evidence when a real analyzer command fails."""
    root = Path(__file__).resolve().parents[2]
    monkeypatch.syspath_prepend(str(root / "support"))
    from support import check

    small = tmp_path / "small.cpp"
    large = tmp_path / "large.cpp"
    medium = tmp_path / "medium.cpp"
    small.write_text("int main() { return 0; }\n")
    large.write_text(
        "int main() { int divisor = 0; return 10 / divisor; }\n"
        if fails
        else "int main() { return 0; }\n"
    )
    with large.open("a") as source:
        source.write("/*" + "large source " * 50 + "*/\n")
    medium.write_text("int main() { return 0; } /* additional source text */\n")
    sources = [small, large, medium]
    compiler = root / "_build/tools/llvm/bin/clang++"
    analyzer = compiler.with_name("clang-tidy")
    config = root / ".clang-tidy"
    (tmp_path / "compile_commands.json").write_text(
        json.dumps(
            [
                {
                    "directory": str(tmp_path),
                    "file": str(source),
                    "arguments": [str(compiler), "-std=c++23", "-c", str(source)],
                }
                for source in sources
            ]
        )
    )
    result = subprocess.run(
        [
            sys.executable,
            str(root / "support/run_clang_tidy.py"),
            "-j",
            "1",
            "-p",
            str(tmp_path),
            "-clang-tidy-binary",
            str(analyzer),
            "-config-file",
            str(config),
            "-quiet",
        ],
        capture_output=True,
        text=True,
        timeout=0.9,
    )
    assert result.returncode == int(fails), result.stdout + result.stderr
    command = [str(analyzer), f"-p={tmp_path}", "-quiet", f"--config-file={config}"]
    assert check.verify_analysis_completions(result.stdout, set(sources), command) == set(sources)
    records = [line for line in result.stdout.splitlines() if line.startswith("[")]
    assert records[0].endswith(shlex.join([str(large)]))
    assert ("clang-analyzer-core.DivideZero" in result.stdout) == fails
    if fails:
        assert f"{large}: clang-tidy failed with status 1" in result.stdout
