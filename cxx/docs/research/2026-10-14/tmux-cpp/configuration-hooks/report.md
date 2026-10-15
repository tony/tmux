# Command execution needs separate failure, context, and completion owners

2026-10-14 · tmux-cpp/configuration-hooks · research · private

## Summary

Use stable command items with separate owners for parsed failure groups, admission contexts, and completion. Stored definitions prepare fresh execution requests. Accepted children publish after execution returns and before failure pruning; waiting parents retain their insertion tails across resumptions. Configuration, hooks, and user key lists should use this command engine. Eight earlier reference cases across tmux 3.4 and 3.7 establish sourced-file ordering and selected error boundaries. The C++ source capture records contracts under validation and supplies no runtime verification. Configuration, hook behavior, broader target defaults, and native hook completion remain open. Confidence is medium, based on pinned source and the bounded reference study.

## Findings

### Stored failure groups outlive individual executions

Tmux assigns groups to parsed definitions and reuses them when creating queue items. Failure removes later matching groups throughout that queue, including later invocations of the same stored body. Independently parsed identical text has a different definition identity. Mutable execution ownership therefore needs its own lifetime. [S12] [S2] [S8]

Confidence: medium, matching pinned definition and queue source.

### Admission context and completion lineage have different lifetimes

The C++ design gives each admission a mutable context and each item its own failure group. A completion root retains the original submission until all inserted descendants retire, including after the parent's final direct item. Independent later submissions do not delay that boundary. These are separate relationships even when ordinary input initially creates them together. The captured private roles are `CommandQueue::Admission`, `Item`, and `Turn`. [S11]

Confidence: medium, captured ownership contracts and source inspection without runtime verification of the insertion implementation.

### Insertion tails must survive repeated resumptions

Tmux inserts loaded commands after the running source command and retains the last inserted item across file-read callbacks. Replacing that tail with the head on each resume would reverse later batches ahead of earlier ones. The pending head keeps its children from executing, so stable private item links can retain the tail without an externally visible identity registry. [S3] [S2]

The C++ contract stages complete child batches, includes them in capacity accounting, and publishes them after the call returns, before retirement or failure pruning. It retains earlier accepted batches if later preparation or execution fails. Publication must not discover a new allocation or capacity failure. This is the selected C++ ownership contract, not upstream exception behavior. [S11]

Confidence: medium, pinned insertion/acquisition source and an implementation contract awaiting coordinated runtime evidence.

### Reusable definitions prepare fresh owned requests

The C++ source separates immutable `CommandDefinition` storage from one-shot `PreparedCommand` execution. A const-qualified C++23 factory copies a parsed value request into each execution. Mutable requests and continuations remain execution-owned; stored definitions can survive replacement or cancellation. Resources acquired while running a command belong to that execution. [S11]

Confidence: medium, source inspection supports the ownership structure rather than a package or runtime compatibility claim.

### Context copies preserve targets and create fresh extra formats

Source loading copies current target, key event, and flags into separate state, then adds its current-file format. Command hooks copy target/key context and create their hook formats. Event hooks use their resolved event target and captured formats with no invented triggering key. These paths do not copy an arbitrary parent format collection. [S1] [S2] [S5]

Command defaults also differ from observed entity selection. Ordinary pane and window selection update current context conditionally when selection changes; a successful no-op does not justify a universal context rewrite. The C++ contract retains session, exact membership, shared window, and pane identities and revalidates their relationships before default reads. Activity-based linked-session selection remains outside the current default policy. [S13] [S14] [S11]

Confidence: medium, pinned copy/selection paths and captured C++ contracts; broader targeting requires differential probes.

### File errors and startup completion have separate boundaries

The reference study observed nested file commands before the parent suffix, later lines, and caller continuation. Runtime failure skips the failing logical line's suffix while later lines and the caller continue. An unknown command prevents that file's commands while permitting the asynchronous caller to continue. Parse-time environment assignment remains an effect. [S10] [S4]

Acquisition suspends the source head until it can insert loaded commands and release that head. Waiting for descendants while retaining it would deadlock. Configuration completion separately releases the initial client's barrier; clientless startup waits and locks reject while later file lines progress. Concrete source completion and startup completion therefore need distinct owners and cancellation rules. [S3] [S7] [S1] [S10]

Confidence: medium, four scenarios on each real reference binary agree with pinned source; complete file and startup policy remains unmeasured.

### Hook declarations and assigned bodies have separate owners

Hook names, allowed scopes, and trigger support belong in an immutable `HookCatalog`. Owner-local inherited assignments belong in `HookTable` and retain reusable command definitions. Upstream stores hook bodies through its option machinery and iterates assigned members when delivering a hook. A runtime callback collection would omit these option and command contexts. [S6] [S5]

Confidence: medium, pinned assignment and delivery source supports the model; full option-array compatibility still needs its own probes.

### Hook suppression depends on the execution route

Automatic command hooks stop in no-hooks contexts. Explicit hook firing has a separate insertion route. Event admission checks the running server-queue item; a no-hooks item there suppresses both notification and event-hook delivery. Client-queue hook mutations can still produce later event notifications. Command after-hooks select their body before the waiting head retires, and resumption must not select a replacement assignment. [S2] [S5] [S6]

Event delivery revalidates its candidate target state before hook lookup. Captured names and identities can survive an invalid target without forcing the dead owner's local table into that lookup. The 3.7 command-error route also remains distinct from parse diagnostics and the older error path that removes the remaining failure group. [S5] [S2] [S8]

Confidence: medium, pinned queue/notification source without differential hook execution probes.

### Native completion needs an explicit post-mutation contract

The architecture places domain effects in shared C++ operations and command ordering in the queue. Native queries remain queries; entity calls do not invent stock arguments or compound command context. Future event hooks must observe those shared mutation boundaries. Their completion and diagnostics must distinguish primary committed effects from later hook work. A later failure cannot imply rollback or effect-free retry. [S11]

Confidence: medium, a design consequence of the captured ownership model; native hook behavior remains unimplemented and unverified.

## Recommendations

1. Preserve definition groups, independent admission contexts, and completion roots as separate relationships. Prove nested retirement and cancellation before exposing file or hook adapters. Confidence: medium; runtime lifetime or ordering evidence would change the representation. [S11] [S2] [S12]
2. Retain insertion tails across wait turns, stage whole batches within bounds, and publish before pruning failures. Confidence: medium; real nested-source ordering that disagrees would reopen the contract. [S3] [S7] [S10] [S11]
3. Add server scheduling and concrete file/hook completion roles with their actual consumers. Extend contexts and resource budgets when source, key, format, or hook state arrives. Confidence: medium; a demonstrated consumer requiring externally retained item identities would justify them. [S1] [S5] [S11]
4. Specify native hook completion, post-commit errors, and interactive admission before public hook APIs. Confidence: medium; compatibility probes and installed-consumer evidence must settle the remaining choices. [S11] [S5]

## Open questions

- Which coordinated runtime and lifetime checks prove nested insertion, cross-resume tails, completion lineage, failure pruning, bounds, and cancellation for the C++ implementation?
- Which startup, file acquisition, grammar, include, and cancellation policies match both supported releases? Measure stdin, globs, cwd, include depth, conditionals, assignments, parse-only behavior, and deferred diagnostics.
- Which inherited hook-array, death-target, explicit recursion, and suppression cases agree on both real releases? Compare event and command-hook routes.
- Which selection and activity rules complete default targeting, including attachment failures that occur after upstream changes current context?
- Which native completion and hook-failure contracts preserve primary effects and expose later diagnostics? Prove them through installed consumers and interactive key-list admission without retrying committed effects.

## Method

The current dated private run continues the earlier configuration study. Read pinned tmux 3.4 and 3.7 source and the captured C++ command declarations and architecture contracts. The initial snapshot retains consumed `Command` requests and deque groups [S9]; the later source inspection [S11] records working-tree bytes and their hashes separately from product verification. The implementation capture may differ from its recorded base commit. Later-release terminal notes remain leads rather than baseline proof.

S10 retains the earlier owned reference execution: four scenarios on each of two real binaries, giving eight cases. Importing that evidence does not repeat those runs. The new measured source records static inspection only; this continuation ran no product builds, compiler gates, or runtime tests. Configuration and hook compatibility cannot be inferred from source capture.

The strongest simpler alternative keeps whole groups and appends child work. The measured nested-source order requires insertion before the parent's suffix, while reusable failure groups and mutable contexts have different owners. Those requirements support stable items and explicit completion relationships. Separate configuration or hook evaluators would repeat those command-engine responsibilities. File-transfer integration, stored-definition budgets, callbacks, and broader grammar remain unmeasured completion work.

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
| S11 | C++ command ownership and insertion source inspection |  | measured |  | 2026-10-15 | provided | checked |
| S12 | [Tmux 3.7 reusable command definitions and failure groups](https://raw.githubusercontent.com/tmux/tmux/81f88f8517c9fc5371b56cf117530c6b477c96ac/cmd.c) |  | vendor | 81f88f8517c9fc5371b56cf117530c6b477c96ac | 2026-10-15 | fetched | checked |
| S13 | [Tmux 3.7 conditional pane selection context](https://raw.githubusercontent.com/tmux/tmux/81f88f8517c9fc5371b56cf117530c6b477c96ac/cmd-select-pane.c) |  | vendor | 81f88f8517c9fc5371b56cf117530c6b477c96ac | 2026-10-15 | fetched | checked |
| S14 | [Tmux 3.7 conditional window selection context](https://raw.githubusercontent.com/tmux/tmux/81f88f8517c9fc5371b56cf117530c6b477c96ac/cmd-select-window.c) |  | vendor | 81f88f8517c9fc5371b56cf117530c6b477c96ac | 2026-10-15 | fetched | checked |

### Searches

| Date | Where | Query | Results | Note |
|---|---|---|---|---|
| 2026-10-14 | Pinned tmux sources and terminal architecture notes via rg | configuration loading, hook insertion, command group ordering | 9 |  |
| 2026-10-15 | Pinned tmux command queue and captured C++ command ownership sources | failure group, admission context, completion root, deferred insertion | 11 | Static source inspection; no product tests were executed. |
