"""Run clang-tidy in the checker's owned process group, scheduling larger files first."""

import argparse
import json
import os
import shlex
import subprocess
import time
from concurrent.futures import ThreadPoolExecutor, as_completed
from dataclasses import dataclass
from pathlib import Path


@dataclass(frozen=True)
class AnalysisResult:
    """Retain one exact analyzer invocation, ordered diagnostics, duration, and exit status."""

    invocation: list[str]
    output: str
    seconds: float
    returncode: int


def source_priority(source: Path) -> tuple[int, str]:
    """Prefer larger translation units, breaking ties by path for deterministic admission."""
    return -source.stat().st_size, str(source)


def analyze_source(source: Path, command: list[str]) -> AnalysisResult:
    """Analyze one source with unchanged flags and preserve interleaved stdout and stderr."""
    invocation = [*command, str(source)]
    started = time.perf_counter()
    result = subprocess.run(invocation, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    return AnalysisResult(
        invocation, result.stdout, time.perf_counter() - started, result.returncode
    )


def main() -> int:
    """Analyze every selected source and retain diagnostics after individual failures."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("-p", type=Path, required=True)
    parser.add_argument("-j", type=int, default=0)
    parser.add_argument("-clang-tidy-binary", required=True)
    parser.add_argument("-config-file", required=True)
    parser.add_argument("-quiet", action="store_true")
    arguments = parser.parse_args()
    records = json.loads((arguments.p / "compile_commands.json").read_text())
    sources = sorted(
        {(Path(record["directory"]) / record["file"]).resolve() for record in records},
        key=source_priority,
    )
    if not sources or arguments.j < 0:
        parser.error("analysis requires sources and a nonnegative job count")
    command = [arguments.clang_tidy_binary, f"-p={arguments.p}"]
    if arguments.quiet:
        command.append("-quiet")
    command.append(f"--config-file={arguments.config_file}")
    failed = False
    with ThreadPoolExecutor(max_workers=arguments.j or os.process_cpu_count() or 1) as workers:
        tasks = [workers.submit(analyze_source, source, command) for source in sources]
        for count, task in enumerate(as_completed(tasks), 1):
            result = task.result()
            print(
                f"[{count}/{len(sources)}][{result.seconds:.1f}s] {shlex.join(result.invocation)}",
                flush=True,
            )
            if result.output:
                print(result.output, flush=True)
            if result.returncode != 0:
                reason = (
                    f"signal {-result.returncode}"
                    if result.returncode < 0
                    else f"status {result.returncode}"
                )
                print(f"{result.invocation[-1]}: clang-tidy failed with {reason}", flush=True)
            failed |= result.returncode != 0
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
