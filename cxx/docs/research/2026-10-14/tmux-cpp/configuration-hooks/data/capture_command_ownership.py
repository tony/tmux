"""Capture command ownership source and design contracts without executing product tests."""

from __future__ import annotations

import hashlib
import json
import subprocess
from pathlib import Path


def main() -> None:
    """Record exact local source bytes separately from runtime verification evidence."""
    head = subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip()
    files = (
        "cxx/src/commands/command.hpp",
        "cxx/src/commands/command_context.hpp",
        "cxx/src/commands/command_definition.hpp",
        "cxx/src/commands/prepared_command.hpp",
        "cxx/src/commands/command_list.hpp",
        "cxx/src/commands/command_queue.hpp",
        "cxx/src/commands/command_queue.cpp",
        "cxx/src/commands/format_target.cpp",
        "cxx/docs/command_execution.md",
        "cxx/_build/command-context/next-items.md",
        "cxx/_build/command-insertion/plan.md",
    )
    identities = {}
    print("Source inspection only; no compiler or runtime tests were executed.")
    print(f"Base commit: {head}; captured working-tree bytes may differ from that commit.")
    for name in files:
        content = Path(name).read_bytes()
        identities[name] = hashlib.sha256(content).hexdigest()
        print(f"\nFILE {name}\nSHA256 {identities[name]}\n{content.decode()}")
    Path(__file__).with_name("command-ownership-source.json").write_text(
        json.dumps({"base_commit": head, "source_sha256": identities}, indent=2) + "\n"
    )


if __name__ == "__main__":
    main()
