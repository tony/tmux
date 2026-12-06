"""Measure release ownership and repeated simultaneous startup on owned sockets."""

import hashlib
import json
import os
import subprocess
import sys
import time
from pathlib import Path
from tempfile import TemporaryDirectory

ROOT = Path.cwd()
sys.path[:0] = [str(ROOT), str(ROOT / "_build/dev/python")]
os.environ["TMUX_CXX_DAEMON"] = str(ROOT / "_build/dev/tmux-cxx")

from tests.compat.test_cpp_server_startup import (
    StartupWorkspace,
    test_simultaneous_starters_share_one_committed_daemon,
)
from tests.conftest import fixture_environment

started = time.perf_counter()
native = subprocess.run([
    str(ROOT / "_build/dev/server_test"),
    "--gtest_filter=ServerStartup.LockReleasePrecedesDescriptorRetirement",
], check=True, text=True, capture_output=True)
print(native.stdout, end="")
for case in range(25):
    with TemporaryDirectory(prefix="lock-", dir=ROOT / "_build") as directory:
        environment = fixture_environment()
        environment["TMUX_CXX_TMPDIR"] = directory
        workspace = StartupWorkspace(Path(directory), environment)
        try:
            test_simultaneous_starters_share_one_committed_daemon(workspace)
        finally:
            workspace.stop()

inputs = (
    "src/connection/server_socket_lock.cpp",
    "src/connection/server_socket_lock.hpp",
    "src/client/server_startup.cpp",
    "src/server/daemon.cpp",
    "tests/cpp/server_startup_test.cpp",
    "tests/compat/test_cpp_server_startup.py",
    "_build/dev/tmux-cxx",
    "_build/dev/server_test",
)
record = {
    "release_regression": "pass",
    "simultaneous_pairs": 25,
    "failed_pairs": 0,
    "seconds": time.perf_counter() - started,
    "sha256": {name: hashlib.sha256((ROOT / name).read_bytes()).hexdigest() for name in inputs},
}
Path(__file__).with_name("startup-result.json").write_text(json.dumps(record, indent=2) + "\n")
print("Release regression passed; 25 simultaneous pairs passed on owned sockets.")
