# Configuration and hooks should share ordered command execution

2026-10-14 · tmux-cpp/configuration-hooks · research · private

## Summary

Use reusable command definitions, freshly prepared requests, and stable queue
items with explicit context. Configuration, sourced files, hooks, and user key
bindings then share the command engine and entity operations. Keep hook names
in a catalog and assignments in owner-scoped tables. Eight reference cases
passed across tmux 3.4 and 3.7, establishing nested insertion and distinct error
boundaries. The C++ application has not implemented configuration or hooks.
Confidence is medium: one reference study and pinned source support the measured configuration boundaries; the proposed structure and hook contingencies still need implementation evidence.

## Findings

### Stored commands need separate definitions and executions

The current C++ commands consume owned requests, and their queue appends whole groups. Hook assignments store command bodies for repeated use. Separate reusable definitions from prepared requests and queue items before adding stored hooks or key lists. [S9] [S6]

Confidence: medium, captured current source and pinned upstream storage.

### Inserted commands run before the caller continues

Sourced commands enter after the running source command. File acquisition suspends that head; once acquisition completes, the head retires and inserted commands can execute. Nested source order places file commands before the parent line suffix, later lines, and caller continuation on both reference binaries. [S3] [S7] [S10]

Confidence: medium, one study covers both real reference binaries and agrees with pinned source within the named cases.

### File errors have different execution boundaries

A runtime error skips the failed logical line's suffix while later lines and the caller continue. An unknown command during parsing prevents all commands from that file but still permits the asynchronous source caller to continue. Parse-time environment assignments are a separate effect and cannot be promised transactional rollback. [S4] [S3] [S10]

Confidence: medium, one reference study measures command effects; environment effects were read in source and remain unmeasured.

### Configuration and event hooks need a server-owned queue

Startup configuration runs without an invoking client. Its completion releases the initial client. Both reference binaries reject clientless wait and lock commands while later source lines progress. The startup execution barrier is therefore separate from socket readiness and per-client queue ownership. [S1] [S10]

Confidence: medium, one reference study measures clientless rejection and progress; the complete startup barrier policy remains source-derived.

### Hooks retain definition groups and fork execution context

Hook commands are inserted after their triggering item. Failure removal scans later matching groups; these groups originate in stored command definitions, not individual execution ownership. Event delivery selects live targets and hook tables, then forks execution state with hook suppression. Command after-hooks and event hooks have different suppression rules. [S2] [S8] [S5]

Confidence: medium, pinned queue and notification source without hook probes.

### Hook assignments are mutable option state

Built-in names and permitted scopes describe support. Assigned numeric members hold command bodies and follow owner inheritance. Keep an immutable `HookCatalog` and mutable `HookTable`; a callback registry does not represent this option model. Command after-hooks use declared primary names, and modern command-error hooks require a separate policy from parse diagnostics. [S6] [S2] [S8]

Confidence: medium, pinned assignment and command execution source.

## Recommendations

1. Separate `CommandList` definitions, `PreparedCommand` requests, and stable
   `CommandQueueItem` ownership. Retain definition-group identities and defer
   insertion until the current execution returns. Confidence: medium; a queue
   representation with the same identity and ordering guarantees would change
   the container choice. [S9] [S2]
2. Add explicit client, target, source, and hook context plus a server-owned
   queue before configuration or hook adapters. Confidence: medium; additional
   startup and target probes may refine the barrier and fallback rules.
   [S1] [S5] [S10]
3. Keep file diagnostics separate from failed command execution and preserve
   the measured caller continuation. Confidence: medium; conflicting real-binary
   evidence would reopen the boundary. [S3] [S7] [S10]
4. Declare native mutation-hook delivery and post-commit failure behavior
   before exposing hook APIs. Confidence: medium; this is a design consequence
   of shared mutation ownership, not verified native hook behavior. [S9] [S5]

## Open questions

- Which deferred insertion representation preserves cancellation, output
  routing, retained group identity, and capacity admission? Implement and test
  these invariants in the shared queue before adding adapters.
- Which complete startup, file acquisition, grammar, and include policies
  match the supported releases? Measure stdin, globs, target cwd, include depth,
  conditionals, assignments, and parse-only behavior.
- Which target fallback and suppression boundaries hold for death events and
  repeated hook firings? Probe both stock releases before finalizing delivery.
- Which native completion and hook-failure contracts avoid rollback claims and
  retries after primary effects? Specify them and test all entry paths.

## Method

Read pinned tmux 3.4 and 3.7 source, the current C++ command interfaces, and
terminal architecture notes. Treat later-release notes as leads; the pinned
sources determine release-specific claims. Capture upstream files with hashes
and exact witnesses. Import the completed owned reference probe, including
actual commands and outputs; do not present its capture as another execution.
Its four scenarios ran on each of two real binaries, giving eight cases on
2026-10-14. They cover configuration ordering and selected errors, not complete
configuration, hook behavior, protocol traffic, or C++ implementation. Compare
one shared command engine with separate configuration/hook evaluators; the
latter repeat context, ordering, and cancellation responsibilities. No product
code or tool dependencies changed during this study.

## Sources

| Id | Source | Author | Kind | Ref | Retrieved | Capture | Check |
|---|---|---|---|---|---|---|---|
| S1 | [Tmux 3.7 configuration loading](https://raw.githubusercontent.com/tmux/tmux/81f88f8517c9fc5371b56cf117530c6b477c96ac/cfg.c) |  | vendor | 81f88f8517c9fc5371b56cf117530c6b477c96ac | 2026-10-14 | fetched | checked |
| S2 | [Tmux 3.7 command queue](https://raw.githubusercontent.com/tmux/tmux/81f88f8517c9fc5371b56cf117530c6b477c96ac/cmd-queue.c) |  | vendor | 81f88f8517c9fc5371b56cf117530c6b477c96ac | 2026-10-14 | fetched | checked |
| S3 | [Tmux 3.7 source-file operation](https://raw.githubusercontent.com/tmux/tmux/81f88f8517c9fc5371b56cf117530c6b477c96ac/cmd-source-file.c) |  | vendor | 81f88f8517c9fc5371b56cf117530c6b477c96ac | 2026-10-14 | fetched | checked |
| S4 | [Tmux 3.7 command syntax and parse contexts](https://raw.githubusercontent.com/tmux/tmux/81f88f8517c9fc5371b56cf117530c6b477c96ac/cmd-parse.y) |  | vendor | 81f88f8517c9fc5371b56cf117530c6b477c96ac | 2026-10-14 | fetched | checked |
| S5 | [Tmux 3.7 event hooks and notifications](https://raw.githubusercontent.com/tmux/tmux/81f88f8517c9fc5371b56cf117530c6b477c96ac/notify.c) |  | vendor | 81f88f8517c9fc5371b56cf117530c6b477c96ac | 2026-10-14 | fetched | checked |
| S6 | [Tmux 3.7 hook and option assignment](https://raw.githubusercontent.com/tmux/tmux/81f88f8517c9fc5371b56cf117530c6b477c96ac/cmd-set-option.c) |  | vendor | 81f88f8517c9fc5371b56cf117530c6b477c96ac | 2026-10-14 | fetched | checked |
| S7 | [Tmux 3.4 source-file operation](https://raw.githubusercontent.com/tmux/tmux/9ae69c3795ab5ef6b4d760f6398cd9281151f632/cmd-source-file.c) |  | vendor | 9ae69c3795ab5ef6b4d760f6398cd9281151f632 | 2026-10-14 | fetched | checked |
| S8 | [Tmux 3.4 command queue](https://raw.githubusercontent.com/tmux/tmux/9ae69c3795ab5ef6b4d760f6398cd9281151f632/cmd-queue.c) |  | vendor | 9ae69c3795ab5ef6b4d760f6398cd9281151f632 | 2026-10-14 | fetched | checked |
| S9 | Current C++ command ownership and queue interfaces |  | measured |  | 2026-10-14 | provided | checked |
| S10 | Isolated tmux 3.4 and 3.7 configuration reference executions |  | measured | 2026-10-14 | 2026-10-14 | provided | checked |

### Searches

| Date | Where | Query | Results | Note |
|---|---|---|---|---|
| 2026-10-14 | Pinned tmux sources and terminal architecture notes via rg | configuration loading, hook insertion, command group ordering | 9 |  |
