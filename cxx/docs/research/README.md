# tmux compatibility and toolchain research

## Reading configuration files

The same `source-file` request can finish differently on stock tmux 3.4 and
3.7. Both clients returned all 50,176 bytes of a regular file and reported
`ENOENT` for a missing path. Reading a directory ended with zero bytes and a
successful completion on 3.4. Version 3.7 returned `EIO`. A reader that
needs to match the older client must allow empty success in that case.

Both releases read a file and standard input for an ordinary command client.
Both rejected `source-file -` for a control client. The October 2026 record
includes the binary fingerprints, ten wire cases, and six command cases.
[Recorded observations](2026-10-14/tmux-cpp/configuration-acquisition/data/reference-evidence.json)
· [3.4 file reader](https://github.com/tmux/tmux/blob/9ae69c3795ab5ef6b4d760f6398cd9281151f632/file.c)
· [3.7 file reader](https://github.com/tmux/tmux/blob/81f88f8517c9fc5371b56cf117530c6b477c96ac/file.c)

## Hook inheritance and selection timing

On tmux 3.4 and 3.7, a local hook array replaces the entire inherited array.
An empty local assignment hides the global members. Removing the local
assignment exposes them again. A waiting command kept the after-hook
definition it had already selected. A queued event saw the replacement
definition at delivery.

The probe ran 13 cases per release on isolated servers. One version
difference matters for callers handling errors. A failed command execution
fired `command-error` on 3.7. A parse failure did not fire it, and 3.4
lacked the hook.
[Probe](2026-10-15/tmux-cpp/configuration-hooks/data/probe_hooks.py)
· [Observations for both releases](2026-10-15/tmux-cpp/configuration-hooks/data/hook-reference-validated.log)
· [3.7 event delivery](https://github.com/tmux/tmux/blob/81f88f8517c9fc5371b56cf117530c6b477c96ac/notify.c)

## Which session is current inside a hook?

When the caller selected another session’s already-active window, tmux ran
the target session’s `after-select-window` hook. Both the hook and the next
command saw the caller’s session as current. Selecting a different window
in the target session made that session current for both commands. The
observed outputs agree on 3.4 and 3.7.
[Window-selection results](2026-10-16/tmux-cpp/configuration-hooks/data/window-selection-reference.log)
· [3.4 selection code](https://github.com/tmux/tmux/blob/9ae69c3795ab5ef6b4d760f6398cd9281151f632/cmd-select-window.c)
· [3.7 selection code](https://github.com/tmux/tmux/blob/81f88f8517c9fc5371b56cf117530c6b477c96ac/cmd-select-window.c)

Explicit firing with `set-hook -R` produced matching status and output in
17 scenarios per release. In the waiting case, a second client replaced
the hook while its first member was suspended. On resumption the original
second member still ran.
[Explicit-firing probe](2026-10-16/tmux-cpp/configuration-hooks/data/explicit_firing.py)
· [Results by scenario](2026-10-16/tmux-cpp/configuration-hooks/data/explicit-firing.json)

## Releasing the startup lock

Linux v6.18 calls `fsnotify_close(file)` before `locks_remove_file(file)`
during final file release. A starter woken by the close notification can
therefore attempt to acquire a lock that the kernel still holds. In the
C++ study, explicitly releasing the lock before closing the descriptor
passed the release-ordering regression and all 25 pairs of simultaneous
starts on isolated sockets. Forced owner death and the cause of the
original timeout remain open.
[Kernel release sequence](https://github.com/torvalds/linux/blob/v6.18/fs/file_table.c)
· [Measurement harness](2026-10-16/tmux-cpp/server-startup-lock-release/data/measure_startup.py)
· [Results and input hashes](2026-10-16/tmux-cpp/server-startup-lock-release/data/startup-result.json)

## C++26 features in the October toolchain

Clang 23.1.3 and GCC 15.2.0 both used GCC 15 standard-library headers.
In C++26 mode, both accepted generated `static_assert` messages,
deleted-function explanations, and boolean tests of `from_chars` results.
The negative cases checked that the compilers emitted the intended
diagnostic text. Both rejected the probes for reflection, contracts, and
`std::execution::just`. These results identify candidates for the optional
preset. The project baseline remains C++23.
[Feature probe](2026-10-16/tmux-cpp/cxx26-adoption/data/probe_toolchain.py)
· [Results by compiler and mode](2026-10-16/tmux-cpp/cxx26-adoption/data/installed-feature-probes.log)

## Trying stdexec at the native request boundary

The pinned stdexec revision supported `async_scope::spawn` and
`on_empty`. Both C++23 compilers ran a queued-cancellation example where a
stop request arrived before the queued effect executed. The scope drained
and the effect never ran. This covers cancellation before execution.
Socket readiness, Python and Node delivery, and cancellation after a
request has sent bytes still need an integrated trial.
[Pinned scope implementation](https://github.com/NVIDIA/stdexec/blob/019500cfb93638b9dbf796e6df061a5548342427/include/exec/async_scope.hpp)
· [Queued-stop source and results](2026-10-29/tmux-cpp/stdexec/data/queued-stop.json)

The median syntax-only compile took 0.167 seconds for the baseline and
1.324 seconds with the header in this study. Whole-project build cost and
runtime throughput remain unmeasured.
[Compiler observations](2026-10-29/tmux-cpp/stdexec/data/probes-corrected.log)

## Where the build and analyzer spent time

| Experiment | Observation | Scope |
| --- | --- | --- |
| Reduce the state header’s client and pane dependencies | Median compiler CPU fell from 2.229 to 1.727 seconds. Analyzer CPU fell from 2.919 to 2.710 seconds, with overlapping ranges. | Three paired measurements of one window-selection operation. [Medians and ranges](2026-10-16/tmux-cpp/server-state-header-dependencies/data/comparison.json) |
| Split terminal state and history tests | Combined median CPU was 37.21 seconds before and 36.86 after. All 23 tests and 20 distinct diagnostics were preserved. | One subsequent cold analysis finished in 292.63 seconds against a 300-second budget. The margin was 7.37 seconds. [Paired measurements](2026-10-16/tmux-cpp/analysis-phase-costs/data/terminal-test-boundary.log) · [Cold run](2026-10-16/tmux-cpp/analysis-phase-costs/data/terminal-boundary-checkpoint.log) |
| Change how GoogleTest prints a protocol enum | Analyzer steps for one test fell from 225,000 to 42,235. All four profiles retained the same 73 diagnostics. | Eleven of fourteen test bodies still reached the exploration limit. Whole-gate impact was unmeasured. [Printer experiment](2026-10-30/tmux-cpp/tmux-cpp-build-cost/data/enum-printer-analysis-audit.log) |

The October 30 Ninja log recorded 3,397.537 occupied worker-seconds in
352.122 seconds with ten workers. Holding command durations fixed, even
perfect scheduling requires at least 339.754 seconds. Occupied time
includes waits, so the log alone cannot attribute the delay to CPU
contention.
[Analyzer and scheduling measurements](2026-10-30/tmux-cpp/tmux-cpp-build-cost/data/analysis-path-and-scheduling-audit.log)

A separate cold GCC and C++26 benchmark with private precompiled headers
completed both builds and test suites in 273.283 seconds. The study has
one complete timing for that configuration.
[Cold compiler matrix](2026-10-30/tmux-cpp/tmux-cpp-build-cost/data/cold-cached-matrix.log)
