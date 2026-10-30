# Independent C++23 tmux implementation goal

Status: active, resumed from the 2026-10-16 [local checkpoint](docs/progress.md#local-commit-and-pause-checkpoint). The user activated the complete supplied objective on 2026-10-05. This acceptance contract retains the original implementation scope and the approved architecture, naming, documentation, tooling, and compatibility requirements. Full tmux compatibility remains unfinished.

Implement an independently buildable C++23-or-newer tmux implementation
entirely inside `cxx/`. Deliver a working terminal multiplexer, compatibility
with explicitly tested stock tmux clients, and typed native tmux-control bindings
for Python through nanobind and Node.js through Node-API.

This is an implementation goal, not a scaffolding exercise. A successful
configure, a renamed source tree, an importable extension, or mocked binding
tests do not constitute completion. Follow `cxx/AGENTS.md` throughout.

## Current work: verification headroom and target parity

Restore broad analysis headroom before extending the command set, then compare
partial missing read targets against both declared stock baselines.
The [hook execution contract](docs/command_execution.md#hook-delivery-follows-the-mutation-boundary)
records the storage and execution boundaries measured on tmux 3.4 and 3.7.

- [x] H0: Measure inherited arrays, sparse append, waiting definition selection,
  event delivery, queue-specific suppression, failure groups, dead targets,
  and release-specific error hooks on owned reference servers.
- [x] H1: Add bounded owner-local `HookTable` storage using reusable command
  definitions. Preserve absent/empty overrides, empty indexed members, numeric
  order, first-free append, and already-admitted definitions after replacement.
- [x] H2: Register supported hook declarations with their entity owners and
  add committed event facts to the shared operations. Advance server work
  independently of startup configuration; keep event admissions separate from
  startup completion. Revalidate targets and inherited assignments at ordered
  server-queue delivery.
- [x] H3: Add typed hook operations and stock adapters, with explicit scopes,
  atomicity policy, resource bounds, and unsupported-trigger rejection. Prove
  closing hooks finish before automatic daemon exit and other clients progress
  while hook work waits.
- [x] H4: Declare command after-hooks, retain initial selections across waits,
  provide hook formats, and preserve explicit firing and queue-local suppression.
  Route configurable key command lists through observed admissions. Exercise
  mutations inside resumed hook continuations against the suppression rules.
- [x] H5: Expose native primary-effect completion and separate bounded hook
  diagnostics through both bindings. Prove installed consumers, cancellation,
  pending definition replacement, native/stock/key mutation parity, and all gates.

H3 is complete. Six typed hook operations and stock `set-hook`/`show-hooks`
adapters share explicit owners, atomic validation, bounded storage, and retained
command definitions. FIFO-backed production tests prove waiting, replacement
retention, independent client progress, shutdown cancellation, and closing-hook
lifetime. Independent review and all configured gates pass; the
[runtime checkpoint](docs/progress.md#hook-runtime-checkpoint) records evidence
and the corrected explicit-target and terminal-restoration behavior.

H4 is complete for the currently registered commands. Command-owned after-hooks
retain initial targets, arguments, and selected bodies through waits. Default
and configured keys use observed queue admissions. Native resumed mutations
and real tmux 3.4/3.7 command and terminal comparisons prove queue-local hook-event
suppression, automatic-hook suppression, and explicit firing. Independent review
and all configured gates pass; the
[resumption checkpoint](docs/progress.md#hook-resumption-checkpoint) records
the execution evidence and declaration audit.

H5 exposes copied hook diagnostics through C++, synchronous and asynchronous
Python, and Node promises. Primary mutations retain their completion semantics;
diagnostic records preserve captured facts and report bounded retention loss.
Native, stock, key, cancellation, replacement, and installed-consumer checks pass.
Independent review and the final configured gates pass; the
[diagnostics checkpoint](docs/progress.md#hook-diagnostics-checkpoint) also
retains the broad analysis timeout and its incomplete CPU accounting.

Window-selection hooks separate assignment lookup ownership from execution
context. Focused native
and real tmux 3.4/3.7 tests pass for unchanged, changed, next, and previous
selection. All configured gates and independent review pass for this increment;
the [window-hook checkpoint](docs/progress.md#window-selection-after-hook-checkpoint)
records its evidence.
Hook formats now retain parsed command arguments and captured entity facts
through waits, assignment replacement, and entity deletion. Stock rename expands
its replacement against the target while retaining the original hook argument.
The separate local commits each pass their development build, mid checks, and
full CTest run. Compiler matrices, documentation, sanitizers, fuzzing, installed
packages, and standalone consumers pass for the combined implementation.
Analysis now audits dependency-current CMake objects and passes after resuming
completed work. The earlier cold verification invalidated all 434 authored
objects and exceeded the unchanged five-minute budget after completing 309.
The [analysis and startup checkpoint](docs/progress.md#analysis-and-startup-checkpoint)
records complete incremental coverage, the cold failure, and the verified
cooperative startup-lock release fix. The
[hook-format record](docs/progress.md#hook-format-checkpoint) retains its two
minor review follow-ups.

Server state now forward-declares owned clients and panes and defines its
lifetime functions alongside their complete types. Direct users include the
entity definitions they require. The compiler matrix, installed consumers,
and all configured checks pass with unchanged inputs. A separate cold analysis
run still exceeded five minutes after completing 375 of 434 objects. The
[state dependency checkpoint](docs/progress.md#server-state-dependency-checkpoint)
records the limited local CPU improvement and the remaining timing failure.

Pane target resolution now separates observation from membership selection.
Three paired samples reduced median analyzer CPU time from 14.28 to 4.60
seconds; existing target tests and all configured gates pass. The
[membership checkpoint](docs/progress.md#pane-membership-selection-checkpoint)
records the local result and the still-open cold budget.

Pane resize parsing now gives partial request state its own operation-local
owner. Three paired samples reduced median analyzer CPU time from 15.21 to
1.50 seconds, and 278,898 compared argument sequences preserved requests and
errors. Command headers now include description contracts; registration users
include the registry directly. Independent reviews and all eight configured
gates pass. The [resize and declaration checkpoint](docs/progress.md#pane-resize-and-command-declaration-checkpoint)
records the separate changes and their evidence.

Command-text parsing now owns quotation, argument, and source-line state while
separating byte consumption from iteration. Three paired samples reduced median
analyzer CPU time from 13.71 to 3.86 seconds; 188,194 compared inputs preserved
the four parsing entry modes and their errors. Independent review and all eight
configured gates pass for the runtime change. The
[command-text checkpoint](docs/progress.md#command-text-parser-checkpoint)
records the evidence and subsequent comment correction.

Cold analysis still exceeded five minutes after completing 397 of 434 objects.
The earlier failure at 420 objects remains recorded separately; these runs do
not establish an aggregate regression or improvement. Resuming unfinished work
and the comment-only parser rebuild restored complete coverage. Test profiles
attribute most sampled cost to path exploration; three paired batches favor
the configured ten workers over five. No test split, debug-data change, or
worker-count change was adopted. Keep ten workers and preserve every source,
check, and budget. Require matched evidence before adopting further build or
structural changes.
Other command hooks, observed key command lists, and public hook diagnostics
remain unfinished. The complete objective extends beyond this hook milestone.

Direct pane geometry lookup now copies the matching leaf without materializing
all panes. Existing geometry tests, allocation comparisons, and product checks
pass. A fresh cold analyzer run still exceeded five minutes after 409 of 434
authored objects; resumed coverage passed. The
[rebase and lookup checkpoint](docs/progress.md#rebase-and-direct-pane-lookup-checkpoint)
records the upstream replay, cold documentation fixture fix, and separate
mid-loop timeout and passing remeasurement.

Private project-header caches now reduce shared compiler work during analysis.
One complete cold gate passed in 278.16 seconds after removing all 434 authored
objects and three cache outputs. A later run after rebasing onto current
upstream master exceeded the unchanged 300-second budget at 409 of 437 outputs;
resumed coverage and the other configured gates passed. The rebase preserved
the C++ subtree. Diagnostic classification, input freshness, and complete
coverage remain checked. The [latest checkpoint](docs/progress.md#latest-upstream-rebase-checkpoint)
retains the failed cold run separately from its continuation.

Named control-client departure cases now preserve the four existing scenarios
while reducing sampled compiler/analyzer CPU median from 36.46 to 25.82 seconds.
Documentation inventory covers ordinary, fixture, and parameterized test bodies.
All eight configured gates pass for these changes, including a complete cold
analysis in 281.98 seconds. The
[departure checkpoint](docs/progress.md#control-departure-analysis-checkpoint)
retains earlier cold failures and the limited timing margin. Continue H4 with
every source, check, and budget preserved.

Explicit `set-hook -R` now expands its name against the selected target or
attached client and inserts retained members through the existing command queue.
Partial target facts remain available to formats before execution fallback.
Real tmux 3.4/3.7 comparisons cover nested firing, waits, replacement, linked
targets, and caller-context preservation. Product checks and both alternate
compiler test suites pass. The [explicit firing checkpoint](docs/progress.md#explicit-hook-firing-checkpoint)
records the parser's measured analysis savings, three cold-analysis failures,
and a cold compiler-matrix timeout. Continued checks restore complete coverage;
they do not satisfy the failed cold budgets. Fix structural costs before adding
more tests. H4 and H5 remain open.

Terminal-state and retained-history tests now occupy separate source files with
all existing cases and assertions preserved. Complete cold analysis passes in
292.63 seconds, covering 436 authored sources and three header caches with the
same 869 distinct diagnostics. All other configured checks and incremental
GCC/C++26 checks pass. The [terminal test checkpoint](docs/progress.md#terminal-test-domain-checkpoint)
records the similar aggregate local cost and narrow cold margin. Earlier
failures remain recorded; dependable timing headroom is still unproven.

Window renaming now expands supported formats against its exact targeted
membership and declares `after-rename-window` beside its typed adapter.
Session selection and caller defaults remain intact. Real tmux 3.4/3.7
comparisons, independent review, and all configured product checks pass;
[the window rename checkpoint](docs/progress.md#window-rename-after-hook-checkpoint)
records the evidence and the unchanged broader H4/H5 requirements.

Default next/previous and digit window bindings now admit their registered
commands and retain suffix input through waiting after-hooks. Exact arguments,
target fallback, real terminal clients, and configured product checks pass;
the [window-key checkpoint](docs/progress.md#window-key-command-checkpoint)
retains the analysis overrun and the verified structural correction.
Runtime key-table assignment/removal, retained definitions after replacement,
and ordering behind earlier startup commands are now implemented.
The [runtime-key design checkpoint](docs/progress.md#runtime-key-design-checkpoint)
records the ownership and ordering contract; the
[implementation checkpoint](docs/progress.md#runtime-key-table-checkpoint)
records its supported subset and verification.

H4 implementation order:

1. Declare supported after-hooks beside their commands and compose the hook
   catalog from those descriptions and existing entity declarations. Keep
   command-specific decisions out of transports and generic dispatch.
2. Select after-hook definitions once at the initial successful or waiting
   invocation. Retain them across suspension and replacement, fork the caller's
   context, and include inserted descendants in observed completion. Preserve
   member failure groups and report capacity failures without implying rollback
   of primary effects.
3. Preserve owned hook-format facts and explicit firing through shared lookup
   and queue admission. Keep parsed command arguments and flags distinct
   from committed entity-event subjects. Neither may borrow a transient request
   or live entity. Retain the verified repeated-flag, suspended-context, and
   pane-window compatibility contracts when extending the supported fields.
4. Route configurable key command lists through observed admissions. Verify
   automatic after-hook suppression, server-queue event suppression, and
   explicit firing independently, including resumed continuations. Compare
   both stock releases before declaring each supported behavior.

### Runtime key-table implementation contract

Keep `KeyBindingRegistry` construction-only and freeze supported startup
assignments into `DefaultKeyBindingCatalog`. Reserve `key_table::KeyTable`
for mutable table state. `ServerKeyTables` owns current name lookup, while
`ClientKeyInput` retains its selected table object. A binding owns one reusable
`commands::CommandList`, a normalized key, and its declared metadata.

Seed live defaults once. Removing a binding never restores its default.
Removing the last custom binding can remove the table's name while a client
retains the old empty object; recreating that name must not alias it. Whole-table
removal drops the name before resetting clients selecting that exact object.
Removing root therefore gives those clients a fresh empty root. Prepare fallback
allocation and validate resource bounds before publishing this transition.
Account for client-retained tables as well as named tables and queued bodies.

Put ordinary decoded keys into the invoking client's FIFO before resolving
their table, binding, or target. Earlier commands and inserted descendants run
first; later admissions cannot overtake the key. A move-owned queue callback
provides this ordering boundary without key-specific branches in the queue.
The client adapter resolves state at execution and inserts retained binding
commands before later FIFO work. Keep prompt editing immediate while its root
waits, preserve effect-free admission backpressure, and cancel owned input on
client departure. Waiting commands must leave other clients and PTYs responsive.

Use registered `BindKey`, `UnbindKey`, `RemoveKeyTable`, and `ReadKeyTables`
operations in `key_table/operations/`. Keep `SelectClientKeyTable` with client
operations. Stock `bind-key`, `unbind-key`, `list-keys`, and `switch-client -T`
adapters share those operations with typed Python and Node methods. Return
copied, server-qualified snapshots and canonical command arguments; never
expose table references or registration builders through bindings.

Convert existing direct default actions to retained canonical command lists
before claiming uniform inspection or after-hook behavior. Resolve omitted
targets in the command adapters at execution; preserve hook-visible arguments
instead of fabricating explicit targets. Validate prerequisites at startup and
prepare default command definitions once.

The bounded queue prerequisite and terminal integration are implemented.
Ordinary keys enter the client FIFO before binding and target lookup; their
command bodies insert before later admissions. Client-owned decoded records
keep prompt input available through waiting roots. Tests cover earlier waiting
selection, later admissions, batch boundaries, decoder deadlines, cancellation,
reattachment, queue capacity, and independent PTY progress. Real stock clients,
both bindings, installed consumers, and all configured checks pass. The
[ordered-key checkpoint](docs/progress.md#ordered-terminal-key-checkpoint)
records the evidence and the remaining runtime-table work.

Omitted pane targets now work for `split-window` and `select-pane`. Execution
validates the invoking client, preserves an exact live queued membership and
pane, and otherwise uses attachment then session activity. Native requests
still require pane identities; command arguments remain unchanged. Real tmux
3.4/3.7 comparisons, independent review, and all configured gates pass. The
[pane-target checkpoint](docs/progress.md#omitted-pane-target-checkpoint)
records this prerequisite; canonical default-command conversion remains open.

`copy-mode` and `send-keys -X` now accept omitted targets through the same pane
resolver. `CopyModeAction` retains a validated factory and count independently
of the pane selected at execution; reuse preserves caller context and shared
selection. Real tmux 3.4/3.7 comparisons, independent review, and all configured
gates pass. The [copy-target checkpoint](docs/progress.md#copy-command-target-checkpoint)
records this prerequisite. `send-prefix` now uses the target session's configured
prefix and registered copy-mode keys before program input. Its bounded
continuation retains the original byte, pane, and server identity. Default
command definitions remain unfinished.

`resize-pane`, `next-layout`, `previous-layout`, and `select-layout` now
accept omitted targets through shared live default lookup. Resize adjustments
remain independent of their eventual pane; window lookup retains the exact
membership. Fallback leaves caller context unchanged, including when its pane
has disappeared. Native regressions, real tmux 3.4/3.7 comparisons, independent
review, and all configured checks pass. The
[resize and layout checkpoint](docs/progress.md#resize-and-layout-target-checkpoint)
records this prerequisite; canonical default definitions and mutable key
tables remain unfinished.

Pane adapters now retain exact identities or typed relative offsets. `:.+[N]`
and `:.-[N]` wrap from the resolved window's live active pane while preserving
its exact queued membership. Copy and resize preserve caller context; selection
and splitting retain their existing update rules. Native regressions and real
tmux 3.4/3.7 comparisons pass. The
[relative-pane checkpoint](docs/progress.md#relative-pane-target-checkpoint)
records full product verification, a separate documentation traversal
simplification, and the sanitizer timing failures addressed below.

The sanitizer preset now compiles native code, nanobind, and libvterm at `-O1`
with debug symbols, assertions, fatal ASan/UBSan checks, and fuzz instrumentation
retained. A complete instrumented rebuild and verification with five compiler
workers passes in 269.28 seconds under the 300-second budget. The
[sanitizer checkpoint](docs/progress.md#sanitizer-build-checkpoint)
records 508 passing CTest entries, deliberate fault probes, and earlier failed
runs. Application code is unchanged. Resume the H4 prerequisites below;
dependable cold-analysis headroom remains unproven. Registered commands describe
hook support without duplicating the supported hook-name list.

`paste-buffer` now resolves omitted and relative pane targets through the shared
resolver while preserving caller context and shared selection. Native requests
retain concrete identities. The
[paste-target checkpoint](docs/progress.md#paste-command-target-checkpoint)
records verification, corrected hook support notes, and parallel development
tests. A sanitizer hook-suite timeout remains an unresolved timing concern.
Stock paste now retains its original pane and converted bytes through
backpressure, with cancellation and destination failure handled by the existing
command continuation. Native paste still returns immediate backpressure. The
[paste continuation checkpoint](docs/progress.md#paste-continuation-checkpoint)
records native, real-client, binding, sanitizer, and package evidence.

The [command test boundary checkpoint](docs/progress.md#command-test-boundary-checkpoint)
records complete cold analysis within five minutes after separating target and
client-command tests by responsibility. Cases, assertions, analyzer settings,
and production behavior are unchanged. The
[send-prefix checkpoint](docs/progress.md#send-prefix-command-checkpoint)
records target-session routing, retained input, bounded compatibility discovery,
independent review, and passing product gates.

Stock `detach-client` now registers a typed client action that retains caller
targets through ready command tails and completes through native detachment.
Real tmux 3.4/3.7 comparisons, independent review, both compiler presets, and
all configured product gates pass. The
[stock-detach checkpoint](docs/progress.md#stock-detach-command-checkpoint)
records the PTY closure fixture correction and retained verification failures.
Sustained command traffic can postpone departure; that documented scheduling
limit remains open.

Default keys now retain canonical command definitions parsed once at startup.
Every matched default enters the shared command queue, including copy-mode
actions and deferred detachment. The
[default-key checkpoint](docs/progress.md#default-key-command-checkpoint)
records preserved arguments, queue and mode regressions, the partial-Escape
scheduling correction, independent review, and passing product gates.
The complete H4/H5 requirements remain unfinished. The earlier proposed
`after-send-prefix` is not declared by either tmux 3.4 or 3.7; source and
real-binary checks reject adding that nonexistent baseline hook.

The first runtime slice supports complete replacement bodies, individual and
whole-table removal, client table selection, and typed inspection. Native and
stock tests cover retained objects, same-name recreation, empty root history,
startup FIFO ordering, waiting bodies, copy-mode fallback, and bounded failures.
Python, asyncio, Node, and installed consumers use the shared C++ operations.
Independent review and all configured gates pass. The
[runtime-key checkpoint](docs/progress.md#runtime-key-table-checkpoint) retains
earlier failures and the measured compiler-cost investigation. Private caches
reduce repeated header work in expensive verification presets. A fresh complete
cached matrix passes in 273.33 seconds with identical ordinary source inventories;
dependable cross-host margin remains unproven.

Mode commands now declare `after-copy-mode` and `after-send-keys`, sharing
session-qualified pane resolution with `send-prefix` and the common flag parser.
The [mode-hook checkpoint](docs/progress.md#pane-mode-after-hook-checkpoint)
records real-binary comparisons, independent review, and passing product gates.
`paste-buffer` now declares `after-paste-buffer`, retaining its pane, bytes,
parsed arguments, and selected hook through input backpressure. The
[paste-hook checkpoint](docs/progress.md#paste-after-hook-checkpoint) records
real-reference comparisons, nested waits, cancellation, and passing gates.
`resize-pane` and `select-layout` now retain qualified pane and membership
targets for their command-owned hooks. Shared flag parsing preserves repeated
values. The [layout-hook checkpoint](docs/progress.md#resize-and-layout-after-hook-checkpoint)
records native and tmux 3.4/3.7 comparisons, independent review, and passing gates.
`select-pane` now inserts its hook only when active selection changes;
`split-window` retains its created pane for hooks and later caller commands.
Both preserve resolved linked-window membership and share flag parsing.
The [pane-selection checkpoint](docs/progress.md#pane-selection-and-split-after-hook-checkpoint)
records real-stock comparisons, independent review, all passing gates, and a
separate correction to the EOF test's descriptor ownership.
`new-session` and `new-window` now retain created membership and pane targets
for their command hooks while detached creation preserves caller defaults.
Stock and local session creation share flag declarations and validation.
The [creation-hook checkpoint](docs/progress.md#session-and-window-creation-hook-checkpoint)
records native and real-stock comparisons, independent review, passing gates,
and a separate missing-flag diagnostic correction.
`bind-key`, `list-keys`, `unbind-key`, `set-buffer`, and `list-sessions` now
declare their hooks and retain client-derived targets independently of queued
caller defaults. Buffer storage and session listing share typed flag parsing,
including repeated values. Independent review and all configured gates pass;
the [untargeted-hook checkpoint](docs/progress.md#untargeted-command-after-hook-checkpoint)
records the stock comparisons, retained-target tests, and incremental build evidence.
Read commands now declare `after-display-message`, `after-list-panes`, and
`after-list-windows`, retaining resolved targets independently of enumerated
rows. Their common flag parser preserves repeated values. Independent review,
real tmux 3.4/3.7 comparisons, and all configured gates pass; the
[read-hook checkpoint](docs/progress.md#read-command-after-hook-checkpoint)
records target retention, final-value rendering, and incremental build evidence.
`set-option` and `set-hook` now declare their after-hooks and distinguish
assignment storage from command targets. Shared parsing retains repeated flags;
automatic hooks precede explicitly fired bodies. Independent review, real
tmux 3.4/3.7 comparisons, and all configured gates pass. The
[assignment-hook checkpoint](docs/progress.md#assignment-command-after-hook-checkpoint)
records retained targets, self-replacement, ordering, and the reference-test
partition that preserves coverage within existing deadlines.

Local session creation now preserves original CLI flag occurrences and omitted
commands after shared validation. Real C++ and tmux 3.4/3.7 detached creation,
C++ terminal startup, independent review, and all configured gates pass; the
[CLI creation checkpoint](docs/progress.md#cli-creation-argument-checkpoint)
records the argument regressions and full verification scope.

Resumed hook execution now has native mutation coverage, real command and key
comparisons, and deliberate guard-failure checks. The current after-hook catalog
has no missing or invented names relative to tmux 3.4/3.7 for registered command
spellings. Both baselines reject `after-delete-buffer`, `after-show-hooks`,
`after-send-prefix`, and `after-set-window-option`; a general after-hook command
flag does not itself declare an assignable hook.

Investigate broad analysis rebuilds with process-specific accounting and
concurrent host activity recorded. Final incremental coverage passes, but it
does not resolve the earlier broad-rebuild budget failure. Keep the existing
deadline and ordinary development without precompiled headers.
Broader read-target parity remains open: partial missing display targets still
discard resolved ancestor context. Compare live-session/missing-window and
live-window/missing-pane cases with both stock releases before extending that
behavior. Empty, relative, patterned, and ambiguous linked targets, unsupported
display modes, and additional listing flags retain their wider compatibility work.
Repeat timers, `Any`, mouse routing, note-only updates, and quiet failures retain their
separate requirements; reject unsupported forms before effects. Note-only
behavior differs between 3.4 and 3.7. Quiet unbinding can discard a group tail
while suppressing diagnostics and retaining a zero process exit status. Listing
also has release-sensitive presentation. Declare supported behavior without
turning those differences into ambiguous native results.

These checkpoints verify the current command set. Wider command and key
support and the complete application objective remain required. This work
does not require a stdexec dependency.

## Verified checkpoint: client command prompt

Goal: `C-b :` opens a client-owned editor that submits registered commands
through the existing command queue. Printed results use pane view mode;
errors remain recoverable client messages. The complete acceptance contract
remains unchanged as implementation continues.

- [x] P0: Add bounded `PaneCommandOutput` backing reused by copy/view mode.
  Distinguish its source from captured terminal history, preserve navigation
  across appended output, and prepare resize without changing program state.
- [x] P1: Give `ClientPrompt` ownership of editing, cursor, captured target
  values, and display freshness. Share bounded prompt history through the
  server. Preserve UTF-8 boundaries, cell clipping, cancellation, and the
  underlying pane display.
- [x] P2: Register default `command-prompt` and prefix-colon through the same
  typed client action. Declare client-local prerequisites honestly. Retain
  entity-owned syntax and support notes in the existing frozen catalogs. Keep
  input ownership transitions ahead of retained suffix bytes and use one active
  prompt admission per ordinary client.
- [x] P3: Advance attached command queues with existing continuations and
  target revalidation. Let editing receive input while its command waits;
  after submission, retain ordinary suffix keys until the root admission and
  inserted descendants finish. Other clients and PTYs must keep progressing.
- [x] P4: Prove editing, output views, recoverable failures, same-read target
  changes, pending sourced commands, client isolation, and restoration through
  native tests and real C++/tmux 3.4/3.7 clients. Run all configured gates.

P2/P3 are connected: default `command-prompt` and prefix-colon share the frozen
catalog and command queue. Input observes the exact originating root; attached
queues advance and deliver output through pane views and client status.
Focused tests cover real C++/3.4/3.7 terminal clients, external prompt origins,
full queues, sourced waits, target capture, same-read selection, independent
editors, cancellation, and restoration. Departure stops queued commands before
further effects or output and preserves the normal exit/detach handshake.
All eight configured gates and independent review passed for P2/P3/P4.
Each compiler preset passed 400 CTest entries. The complete objective remains
active; configuration, hooks, broader compatibility, and final product audit
continue under the implementation plan.
P0 is verified with source-qualified copy snapshots, independent pane display
freshness, exact prefix-eviction displacement, and native wire version 2. Its
command parser retains entry geometry while the view reflows independently;
a terminal snapshot cannot clone parser continuation. All eight configured
gates passed at the P0 checkpoint. Prompt execution now uses this backing.
P1 is verified with bounded scalar editing, shared command recall, literal
status rendering, and admission-owned display freshness. All eight configured
gates passed, including 380 CTest entries in each compiler preset. The connected
prompt now opens and executes commands; P2/P3/P4 acceptance is verified above.

## Verified checkpoint: natural pane exit

Goal: a completed shell drains its final output, releases its pane, and closes
empty windows and sessions with normal client exit behavior. The complete
acceptance contract remains active.

Keep child completion, collected status, PTY draining, output publication,
resource closure, and graph removal distinct. Reaping remains the sole owner
of child collection; observation methods do not remove entities.

- [x] N0: Record completion independently of PTY EOF and known wait status.
  Drain under the existing byte budget; schedule unfinished drain work without
  waiting for another descriptor event. A descendant holding the slave must
  not strand a completed direct child's pane.
- [x] N1: Prepare non-final pane removal through the window-owned layout.
  Preserve survivor geometry, active pane, zoom, and every linked view. Remove
  all memberships of an empty shared window; close only empty sessions and
  preserve surviving sessions' previous-window selection.
- [x] N2: Publish final raw bytes to admitted native waiters and bounded control
  output before graph removal. Copying into bounded delivery queues is the
  publication boundary; a stalled remote must not retain the graph indefinitely.
- [x] N3: Distinguish explicit detachment from session destruction. Restore
  terminals and send normal EXIT for the last session; preserve the existing
  initially-unattached control-channel policy. Define empty-daemon retirement
  separately from an explicitly served fixture's lifetime.
- [x] N4: Prove child-first and PTY-first completion, multi-turn final output,
  split-pane survival, shared-window cascades, descendant-held descriptors,
  ordinary terminal exit/restoration, and owned resource cleanup. Run all gates.

## Verified checkpoint: ordinary window creation

Goal: an attached user can create and select a new window with `C-b c`;
stock `new-window` uses the same creation defaults and typed operations.
The complete acceptance contract remains active.

Keep creation and selection distinct. `CreateWindow` owns the window, first
pane, and session membership; `SelectWindow` owns session selection. Stock and
key adapters compose them without changing existing native create-only behavior.

- [x] W0: Resolve omitted stock targets at execution from valid queued context,
  invoking client, then session activity. Do not reuse attachment's preference
  for unattached sessions. Preserve explicit targets and detached selection.
- [x] W1: Put first-free index and initial-name defaults in shared window
  creation. Preserve required native wire fields and explicit binding calls.
  Select initial PTY geometry from the destination session's sizing context
  before spawning, independently of another session's linked shared window.
- [x] W2: Register `CreateWindowKeyBinding` beside window operations. Declare
  every required operation in typed key metadata. Return selection change before
  routing retained suffix bytes; keep selection owned by the session membership.
- [x] W3: Prove same-read key/suffix routing, sparse indices, linked sessions,
  initial program geometry, failed creation, and detached behavior. Exercise the
  shared operations through both bindings and real stock clients; run all gates.

## Verified checkpoint: default startup and sessions

Goal: bare invocation starts the C++ server and creates an attached session;
new/attach use normal defaults while preserving explicit stock endpoints.
The complete acceptance contract remains active.

The endpoint resolver selects an explicit path or an owned
`tmux-cxx-<uid>/default` namespace under `TMUX_CXX_TMPDIR` (default `/tmp`).
It never discovers stock servers from `TMUX` or `TMUX_TMPDIR`. A separately
owned launcher uses the same executable, startup locking, a first-client
socketpair, readiness, and bounded child retirement. Wire profile selection
is independent of startup authorization. Native controllers remain connect-only.

- [x] R0: Preserve required-name native wire requests while allowing an omitted
  engine/stock name. Allocate numeric names from a persistent ordinal consumed
  by named creations and collisions. Add session activity and execution-time
  default attachment selection. Validate terminal admission before attached
  creation; failed admission must not leave a session. Pass the invoking
  terminal's dimensions into PTY creation before its program can execute.
- [x] R1: Let typed command adapters construct complete definitions with
  request-derived continuation metadata. Preserve static descriptions for
  commands whose behavior does not depend on flags. No operation-specific
  branches enter parsing, catalogs, or transports.
- [x] R2: Implement explicit/default endpoint resolution and owned daemon startup.
  Validate stock/native/lock path bounds before effects; serialize concurrent
  starters; retain genuine connect failure categories; reject unsafe paths;
  replace only stale owned socket identities. Adopt the inherited first client
  before R. R proves listeners and commits persistent daemon ownership, without
  claiming configuration completion. Startup failure/cancellation retires only
  owned children. A pidfd handoff and collected intermediate separate persistent
  daemon lifetime from the launching client's child-reaping obligation. Lock
  contention uses descriptor readiness, never sleep loops.
- [x] R3: Register new-session/new, attach-session/attach, and the default action.
  Parse syntax before startup. Attached requests use the interactive process;
  detached new uses bounded command exchange without requiring a TTY. Support
  connect-only override and leave native create/list queries connect-only.
  Stock argc-zero startup selects the registered server default command;
  blank control input keeps its existing detach meaning.
- [x] R4: Prove bare/new/default attach, numeric allocation, activity ordering,
  invalid admission, detached operation without a TTY, concurrent startup,
  stale/unsafe paths, cancellation, installed reexecution, and configuration
  ordering. Run all configured gates before recording this slice as complete.

## Verified checkpoint: explicit terminal attachment

Goal: attach the C++ executable to an explicit C++ or declared stock endpoint,
use a real shell, detach, and reattach to the same persistent pane.
The complete acceptance contract below remains active.

Architecture: `client/` owns the local process's socket, signals, and fallback
terminal restoration. `protocol/tmux/InteractiveClientProtocol` owns only
validated attachment traffic and closed lifecycle phases. The server retains
terminal input and rendering through transferred descriptors. Both outbound
roles share pure identification encoding; the bounded `StockCommandExchange`
keeps its separate command lifetime.

The registered `AttachSessionCliAction` accepts `attach -t TARGET`.
Process options select `--socket PATH` and an optional declared `--profile NAME`;
the C++ endpoint defaults to modern framing. Existing native create/list actions
keep using `ServerConnection`. CLI invocation carries endpoint values and
borrowed descriptor numbers; each action returns its process exit status.
`main.cpp` parses process options and invokes the catalog without action branches.

- [x] Extract shared identification values and encoding under `protocol/tmux/`;
  retain existing bounded command behavior and add the attachment state machine.
- [x] Implement `client/client_process.{hpp,cpp}` with `ClientProcessOptions`
  and `run_client_process`: readiness-driven socket/signal handling, bounded
  identification and exit handshakes, and an unbounded attached lifetime.
  Preserve descriptor-transfer progress across partial writes. Keep buffering
  bounded and restore saved terminal attributes and file flags on every exit.
- [x] Adapt CLI invocation, add leading-option parsing, and register the attach
  action under `client/operations/`; propagate remote exit status directly.
- [x] Prove the real PTY lifecycle against the C++ server and pinned tmux 3.4/3.7:
  shell-local state and pane identity survive detach/reattach; resize reaches the
  program; normal detach and abrupt owned-server death restore the terminal.
  A missing target fails without leaving terminal state changed.
- [x] Verify malformed wire phases, fragmentation, descriptor ownership, output
  bounds, profile rejection, cancellation, and shutdown. Run configured native,
  binding, generation, type, documentation, analysis, sanitizer, fuzz, package,
  standalone, and compiler checks before recording this slice as complete.

The later default-startup checkpoint above builds around this same client.
The broader acceptance contract remains active.

## Repository boundary

Treat the existing tmux tree outside `cxx/` as read-only. Do not change its C
sources, headers, build system, configuration, tests, documentation, formatter
rules, ignore files, or CI. Do not move existing files into `cxx/`.

All first-party native implementation in `cxx/`, including both binding
adapters and generated native code, must compile as C++. Use `.cpp` and `.hpp`
for new native files. Do not compile original tmux `.c` files as C++, include
original implementation files, link original tmux object files, or depend on
headers or generated configuration from the parent tree.

Port copies of upstream implementation into `cxx/` where appropriate. Preserve
licenses and attribution, and record the source revision and original paths.
Preserve behavior when porting, while giving the C++ implementation concrete entity and operation boundaries.
The resulting production build must not require the original source tree.

External C libraries and their C ABI headers, including libevent and terminal
libraries, are allowed dependencies. Python tooling/tests, JavaScript or
TypeScript loaders/tests, CMake files, schemas, and documentation are also
allowed. They must not become alternative implementations of the engine.

Keep generated files, build trees, environments, packages, caches, and
project-local tools under `cxx/`. Tests may use owned temporary runtime
directories. Never use or terminate the user's existing tmux server.

## Naming and entity architecture

Put aesthetic clarity and maintainability first: directories, files, types, methods, errors, and metadata should name the tmux concepts they represent. Use a tmux-shaped C++ model rather than a generic application framework. Preserve upstream behavior when translating it, while separating mechanical porting from structural or semantic changes.

Use `Server`, `Session`, `Window`, `WindowLink`, `Pane`, and `Client` as distinct concepts. The server owns persistent catalogs and runtime coordination; entity components own their invariants. Windows can be linked into several sessions. A `WindowLink` carries session-local membership/index information; a window must not have one exclusive parent session. Add concrete `SessionGroup`, `Environment`, `OptionTable`, `KeyTable`, `PasteBuffer`, `Job`, and copy-mode concepts when needed.

Place implementation under `src/{server,session,window,window_link,pane,client}/` and matching public headers under `include/tmux_cxx/`. Put each operation in its entity's `operations/` directory, for example `session/operations/rename_session.cpp` and `pane/operations/split_pane.cpp`. Give typed declarations accompanying headers as needed. Keep the implementation, request/result meaning, validation, and registration description together.

Use snake_case directories/files, PascalCase C++ types, snake_case native functions and Python methods, and camelCase Node methods. Use entity-specific operation names such as `RenameSession`, `SplitPane`, and `AttachClient`. Name the native controller façade `ServerConnection`; reserve `Client` for the tmux client entity. Reserve `Connection` for a logical endpoint or accepted transport lifetime. Name the accepted-client wire state `AcceptedClientProtocol` and the one-command reverse state `StockCommandExchange`; do not hide their unequal roles behind a symmetric `Peer` name. Distinguish handle types from materialized values such as `SessionSnapshot`. Use `TmuxError` with structured, meaningful codes and context; do not export `DomainError` or lose error classifications in translation.

Keep terminal parsing/state under `terminal/`, registered command behavior/targets/queues under `commands/`, native connection lifetimes under `connection/`, and wire behavior under `protocol/{native,tmux}/`. Keep the tmux control channel, command-line grammar, guarded results, notifications, and pane-output encoding under `protocol/tmux/control/`. Split build targets only at useful dependency boundaries; directory structure alone does not require another library.

Use strong identities and explicit ownership, value snapshots, RAII, `std::expected<T, TmuxError>`, constrained registration contracts, and compile-time descriptor validation where applicable. Use `std::move_only_function` for genuinely move-owned continuations and typed variants at closed wire/state boundaries. Borrow byte spans only within valid lifetimes. Use readiness-driven continuations or coroutines with explicit cancellation where useful. Do not introduce unnecessary inheritance, pervasive shared ownership, raw owning pointers, or generic frameworks without demonstrated reuse. Prevent C++ exceptions from escaping C callback boundaries. Resource cleanup must not block indefinitely waiting for child exit.

## Registered operations and command execution

Each operation owns a typed request/result and registration description. The description records exposed native API identity, entity/action name, aliases/options where applicable, required capabilities, effect classification, and the execution entry point. Validate duplicates, schema mappings, and capability references. Preserve stable wire identities when the contract promises them.

Each entity explicitly registers its operations. Startup consumes each validated registry into a distinct immutable catalog. Runtime lookup and invocation receive only the catalog; they must not contain a hardcoded branch for every operation. Adding an operation changes its local implementation/description and explicit build/exposure inputs, without operation-specific edits to transports, the event loop, or language-side semantics. Keep type erasure confined to a narrow lookup boundary and preserve typed identities and results throughout execution.

Implement command parsing, target resolution, command queues, hooks, grouping/error ordering, and waiting continuations separately from catalog lookup. Preserve their supported tmux semantics. Resolve targets at the proper execution point. One waiting client must not block all clients. Native API IDs, stock commands, CLI actions, and interactive actions resolve to the same C++ operations without duplicating engine behavior. Keep daemon startup parsing in `main.cpp`; declare CLI operation adapters through a typed registry and immutable catalog rather than extending an action-specific branch there.

## Current toolchain, reproducible builds

At implementation time, inspect `/etc/os-release`, the architecture, installed
tools, and refreshed Ubuntu package candidates. Verify the newest final Ubuntu
release separately from development images. Use the host's current Ubuntu
release and establish a reproducible test environment on current Ubuntu.

Resolve the latest stable upstream versions that work on the target, with the
latest available stable Ubuntu packages as the minimum acceptable fallback.
Do not copy old version pins from examples or mistake a nightly for a release.
A fallback requires a concrete incompatibility or availability explanation;
do not silently weaken the C++23 requirement.

Resolve and record:

- CMake, CTest, CPack, Ninja, just, Doxygen, Graphviz, and GoogleTest.
- A coherent LLVM suite: Clang/clang++, clang-format, clang-tidy, clangd,
  LLD, LLDB, compiler-rt, llvm-cov, and llvm-profdata.
- The selected C++ standard library and runtime; current GCC for a second
  compiler check.
- Stable CPython, uv, nanobind, scikit-build-core, pytest, Ruff, and ty.
- Node.js Current and the active LTS line, npm, node-addon-api, TypeScript,
  Vitest, oxlint, oxfmt, and oxlint-tsgolint (tsgolint). Select a
  non-experimental Node-API level supported by both
  tested Node lines.
- Required native dependencies and parser/build generators actually used.

Prefer verified upstream distributions, correctly selected LLVM release
packages, or pinned source builds when Ubuntu packages lag. Do not assume a
version-suffixed package is a stable release. Keep installations project-local
or in the test container where practical; do not replace system defaults.

Resolve latest versions during explicit bootstrap or dependency updates, then
pin them. Ordinary builds and tests must not contact a floating `latest`,
rewrite lockfiles, or silently upgrade tools. Record exact versions, sources,
hashes or immutable revisions, Ubuntu identity, and standard-library choice
in `cxx/support/toolchain.lock.toml` and generated build reports. Keep Python
and npm dependency graphs in their own lockfiles rather than duplicating them.
Pin or constrain isolated Python build dependencies too.

Use C++23 as the required baseline, with standard extensions disabled. Set
`CXX_STANDARD_REQUIRED` and target compile features explicitly. Compile-probe
required library facilities. Allow a separate C++26-or-newer preset without
making experimental features mandatory for the C++23 build.

## Build and layout

Use a standalone, target-oriented CMake project with Ninja. The first-party
project declares `LANGUAGES CXX`. Keep include paths, warnings, dependencies,
visibility, PIC, and sanitizer options target-scoped. Explicitly list native
sources. Do not introduce a second authoritative native build in node-gyp.

Use these boundaries, adding files only when implementation needs them:

| Path inside `cxx/` | Responsibility |
|---|---|
| `AGENTS.md`, `GOAL.md`, `README.md` | Rules, acceptance contract, durable usage/status |
| `CMakeLists.txt`, `CMakePresets.json`, `cmake/` | Authoritative target-scoped native build |
| `justfile` | Self-listing, grouped recipes delegating to the authoritative tools |
| `.clang-format`, `.clang-tidy`, `.clangd`, `.gitignore` | Explicit project-scoped tooling |
| `include/tmux_cxx/`, `src/` | Named tmux entities, operations, terminal, commands, connections, protocols |
| `api/` | Small public exposure contract compiled against typed operation descriptions |
| `bindings/python/`, `bindings/node/` | Required native language adapters and package inputs |
| `pyproject.toml`, `uv.lock` | Locked Python build/development workspace |
| `tests/cpp/`, `tests/compat/`, `tests/integration/` | Native, real-client compatibility, and binding acceptance |
| `docs/` | Usage, ownership, errors, compatibility, and API documentation |
| `support/bootstrap.py`, `support/check.py`, `support/toolchain.lock.toml` | Thin bootstrap/check entry points and locked tooling |
| `support/codegen/{python,node}/`, `support/codegen/common/` | Language generation; share only reused machinery |
| `_build/` | Builds, generated output, tools, packages, caches, and reports |

Provide development, release, ASan/UBSan, and GCC presets with separate build
directories. Generate the compilation database inside `cxx/`; configure
clangd to find it without a repository-root symlink or editor configuration.
Formatting and analysis must not inherit incompatible parent-tree settings.

Build a reusable native core, a shared C++ server connection, a separately named `tmux-cxx`
executable, the nanobind extension, and the Node-API addon. Both bindings are
required in the default development and verification configurations. Missing
dependencies must fail clearly, not silently turn a binding off. An explicitly
requested core-only build is not evidence that the full goal passes.

Package adapters may invoke CMake, but must not duplicate its source lists or
compiler configuration. Select a consistent C++ runtime within each build;
validate an alternate standard-library preset independently.

## Prove both bindings in the first functional milestone

Before expanding the feature surface, prove an end-to-end operation through
C++, pytest, and Vitest against the actual C++ server:

1. Start an isolated server built from `cxx/` and create a real PTY-backed
   session and pane.
2. Use the Python extension to mutate that session through the typed tmux API.
3. Use the Node addon to observe and mutate the same server state.
4. Use an unmodified, supported stock tmux client to inspect that state.
5. Send input, observe output, and exercise a real TmuxError.
6. Generate both languages' types and type-check small consumers.
7. Close the language clients and confirm the server/session remains alive.

Run these checks continuously from that milestone onward. Import-only tests,
mock engines, canned replies, and delegation to a stock tmux server do not
satisfy this requirement.

## One authoritative native tmux implementation

Use one authoritative C++ server state and shared registered operations for CLI, interactive actions, stock-client compatibility, and language bindings. Bindings and protocol adapters must not bypass validation, hooks, layout updates, or events, or independently implement tmux behavior.

Provide typed server, session, window, window-link, pane, and client identities; value snapshots; structured `TmuxError` results; capabilities; and scoped subscriptions. Preserve linked-window semantics.

Expose handles resolved against live server state, not mutable implementation pointers. Distinguish server-instance identity, entity lifetime/generation, state revision, and observation cursor. Reject stale or wrong-server handles with a defined error. Garbage collection of a handle must not kill its entity, and connection disposal must not destroy persistent sessions.

Use daemon-backed native tmux control by default. Compile the same C++ `ServerConnection` into both extensions. Communicate with the C++ server using a separately versioned, bounded, framed local native API protocol with explicit version/capability negotiation and server identity. Keep this channel separate from stock tmux IPC and its identification/version rules. Do not implement ordinary binding methods by formatting stock command strings, parsing CLI output, or launching the existing tmux executable.

Explicit startup may launch the new C++ daemon. Module import, type generation, and object finalization must not create sessions or run shell commands. Embedded-engine support is not required.

Maintain separate program/PTY lifetime, persistent terminal parser/state, raw-output retention, and client-specific view/delivery state. Route keys through modes/key tables before program input encoding. Preserve terminal query/reply ordering. Keep client viewport, window layout geometry, pane/program size, and pixel/cell metrics explicit, including multiple-client size arbitration.

Define snapshot consistency, subscription establishment without a missed-event window, bounded queues, and explicit resynchronization after a gap. Separate metadata events, raw pane bytes, interpreted terminal snapshots, and composed client views. Give each representation its own owner-qualified baseline and gaps. A metadata/screen snapshot does not recover discarded raw bytes. Reconnect or redraw must not promise lossless replay without evidence.

Specify cancellation, timeouts, partial failure, effects, and retry behavior. Cancelling a request cannot reverse executed operations, spawned processes, or delivered PTY bytes. Do not retry an uncertain mutation while reconnecting or selecting another protocol profile. Deliver native/language callbacks outside mutation and locking regions, with explicit disposal/shutdown rules.

## Working tmux behavior and protocol compatibility

Select and document concrete upstream releases and client modes for a declared baseline. The existing design names tmux 3.4 as the first target; preserve or explicitly revise that choice through source and real-binary evidence. A target or matching protocol number is not accepted compatibility. Define additional older-release general support as a smaller, named, tested operation/mode subset; do not promise complete upstream parity for older versions.

Provide adapters for both directions: unmodified stock clients connecting to the C++ server, and the C++ client connecting to declared stock servers. Share typed codecs/profile descriptions while keeping connection state machines role-specific. Native bindings continue to exercise the authoritative C++ server by default; stock-server testing must not substitute for the shared-server binding milestone.

Keep transport, wire state, and tmux client attachment distinct. `AcceptedConnection` owns the socket, queued bytes, delivered prefix, and closure point. `AcceptedClientProtocol` owns one accepted client's identification and later wire phases. `Server` owns the corresponding `Client`. `StockCommandExchange` owns only one reverse command exchange. Represent identification, one-shot command/output, attached-terminal, control-mode, draining, detaching, and transport-closing phases as a closed C++ state variant rather than a cross-product of booleans.

Declare `TmuxProtocolProfile` with its protocol number/check rule, framing and descriptor contract, message catalog, payload layouts and ABI requirements, identification sequence, control-mode grammar, and codec references. Declare `TmuxCompatibilityPolicy` with exact releases or justified spans, direction, support tier, operation/mode limits, permitted adaptations, and conformance evidence. Expose `StockConnectionCompatibility` with selected profile, release/evidence, uncertainty, effective support, active quirks, and limits through C++, Python, and Node.

Implement `StockProfileDetector` using observable framing/identification evidence, bounded candidate state, and explicit unknown/ambiguous results. Protocol 8 spans incompatible release details, including the 3.6 header/descriptor change, so its number alone cannot identify a dialect. For ambiguous remote endpoints, use trusted endpoint metadata, a declared profile, or a documented conservative fallback. Do not guess capabilities or trial newly introduced messages against an unknown endpoint. Verify a stock server release with `#{version}` after a compatible connection where available; a local executable's `tmux -V` is not server-release evidence. Revalidate connection assumptions after reconnect.

Keep terminal capabilities distinct from server/API capabilities. Tmux identification feature bits describe the client terminal and have release-sensitive positions. Stock version checking is not native API capability negotiation. Honor selected host byte order, payload widths, descriptor transfer, framing bounds, and profile-specific version masking. Do not reuse the native little-endian codec for host-endian stock messages without an explicit contract.

Track supported, adapted, limited, unsupported, and unknown capability states independently from support tiers and test evidence. Baseline support must deliver working interactive behavior; general older support must enumerate its smaller guarantees. Recognized/unverified profiles must remain marked unverified. Reject known unsupported operations before their effects and preserve unrelated work.

Keep required wire rules in codecs. Declare named quirks/adjustments with applicability, source/rationale, observable consequences, and tests. Apply only policy-permitted safe adaptations; expose changed fidelity, output gaps, and unknown capabilities. Strict behavior must reject an incompatible fidelity-changing fallback when requested. Never fabricate success, silently ignore restrictions, claim rollback of effects, or advertise unimplemented terminal capability.

Implement identification, descriptors, command responses, attach/detach, resize, exit, and supported control-mode framing/notifications for each declared baseline. Parse command-output blocks and asynchronous notifications statefully, preserve unknown notifications, and use the selected guard/output grammar. Declare older grammar, missing-notification, pause/continue, and buffering limitations explicitly.

Use a dedicated socket and the separately named `tmux-cxx` executable. Do not replace the system tmux binary or assume a stock client's auto-start path launches this implementation.

Deliver persistent sessions, windows and linked windows, panes, shell/process lifecycle, splits, selection, resizing, layouts, terminal input/output, terminal-state restoration, scrollback, copy/paste, basic copy mode, and multiple clients. Preserve essential supported commands, configuration, key bindings, formats, hooks, and command ordering. Core lifecycle, correct PTY handling, and usable interactive terminal behavior are required; completion cannot be reduced to a controller-server demonstration.

Resolve terminal REP copy counts, wrapping, and combining ownership against
the selected stock baseline. Whole-glyph bounds now prevent out-of-row writes,
but libvterm's row-limited repetition and clipped resize cells remain fidelity
limits. Memory-safety regressions do not establish terminal parity.

Use differential tests against pinned upstream releases for supported behavior and profile boundaries. Build references only in disposable owned fixtures; their C objects/executables must never become production dependencies. Test real unmodified client/server binaries and both connection directions. Include controlled-negative cases for invalid/ambiguous/mismatched profiles, malformed traffic, descriptor ownership, and non-destructive unsupported operations.

## Python: nanobind, pytest, and distributed typing

Build the extension through nanobind and CMake, with scikit-build-core wheel
and source-distribution packaging. Keep packaging inside `cxx/` and use a
project-local uv environment/workspace with one authoritative uv lockfile.

Expose idiomatic Python names, real typed values, explicit exceptions, context
management, and synchronous tmux operations. Provide asynchronous operations
and subscriptions with specified event-loop delivery and cancellation.
Release the GIL around blocking native work where appropriate; reacquire it
before accessing Python objects. Do not call Python while mutating server
state or after interpreter teardown.

Run Ruff lint and Ruff format checks, and use ty for strict type checking, from the locked uv workspace. Scope inputs to first-party Python tooling, loaders, tests, and generated package interfaces. Configure docstring-presence checks without boilerplate parameter/type repetition. Verify positive installed-package consumers and run intentionally invalid consumers in a harness that expects specific ty failures. Fail warnings and unused/broad suppressions according to the scoped policy; do not replace ty or weaken checks to hide unsupported typing.

Use nanobind's stub generator, preferably its CMake integration, against the
built extension. Ship accurate `.pyi` files and `py.typed` in the wheel.
Generate signatures for arguments, defaults, overloads, return values, enums,
context managers, asynchronous operations, and events. Do not erase the API to
`Any` merely to get type checks passing.

Run pytest against the real compiled module. Test an installed wheel in a
fresh environment with no source-tree import fallback, and prove the sdist
contains the native sources and can build without the parent tmux tree.
Run strict positive and negative type fixtures against the installed package.
Test stable CPython and the Ubuntu-provided version where distinct. Do not
claim free-threaded or stable-ABI support without dedicated evidence.

## Node.js: Node-API, Vitest, and declarations

Use Node-API through `node-addon-api`, not NAN or direct V8 APIs. Build the
`.node` addon through the same CMake project. Keep `package.json`, its lockfile,
loaders, TypeScript configuration, and tests under `cxx/bindings/node/`.

Return promises for operations that can wait. Keep identities and materialized
snapshot data synchronous. Deliver events on the correct JavaScript thread,
with bounded queues, explicit disposal, and environment-cleanup handling.
Do not block the JavaScript event loop or expose unprotected native pointers.
Do not represent integers beyond JavaScript's exact-number range as `number`.

Generate `.d.ts` declarations and useful JSDoc from the authoritative binding
contract. Define package exports and type resolution for every module format
actually shipped. Do not claim unsupported ESM/CommonJS entry points.

Require oxlint linting, oxfmt formatting checks, and tsgolint through the pinned `oxlint-tsgolint` type-aware integration. Lock a compatible TypeScript/Oxc/Vitest set and explicit package inputs. Enable unused-suppression diagnostics. Type-aware linting does not replace compiler type checking: require compiler diagnostics through the proven locked `--type-check` integration or a compatible explicit compiler gate. Verify positive and negative installed-package consumers, and document hand-written functions and generated JSDoc from the canonical contract.

Run Vitest runtime tests against the actual addon and keep lint, format, type-aware lint, and compiler checks independently runnable. A runtime test run does not replace type verification.

Create an npm tarball and install it into a fresh consumer fixture. Verify its
addon, loader, declarations, native dependencies, and daemon discovery without
source-tree paths. Test Node Current and active LTS; verify a single addon
artifact across both where the selected Node-API/OS/architecture contract
claims compatibility. Do not describe this as universal C++ ABI stability.

## Code generation and autocompletion

Keep language-specific generators in `cxx/support/codegen/python/` and
`cxx/support/codegen/node/`; share only reused machinery in
`cxx/support/codegen/common/`.

Use a small explicit public API/binding exposure description under `cxx/api/`, with
compile-validated mappings to entity-owned typed operation descriptions and
registration metadata. Keep behavior authoritative in those C++ operations. Generate or validate the
adapters and declarations from it. Python stub generation must also inspect
the built nanobind module. Prevent independently handwritten Python and
TypeScript contracts from drifting apart. Do not build a general-purpose
binding framework or assume C++23 offers automatic static reflection.

Use `uvx` for pinned packaged CLI tools. Use `uv run --locked` in the local
workspace for project scripts and generators that import project dependencies.
`uvx` tool environments must not be assumed to inherit the workspace lock.
Do not use global pip installs. Dependency-heavy CI generation belongs in the
locked workspace rather than an unconstrained temporary tool environment.

Give generators explicit inputs and outputs, stable ordering, write-if-changed
behavior, and correct CMake dependencies. Write build outputs under `_build/`.
For committed generated interfaces, offer an explicit update and a read-only
check mode that detects missing, changed, and unexpected files. Never hand-edit
generated output to fix a generator defect.

Prove completion and navigation through clangd's compilation database, Python
stubs, and TypeScript declarations. Verify inferred return types and members,
not merely that declaration files exist. Test a missing export or incorrect
signature to prove each verification gate can fail.

## Brief function documentation and prose safeguards

Document every authored first-party callable: public/private functions, helpers, constructors/destructors, overloads, operators, templates, callbacks/lambdas, bindings, tests, and tooling. Use one canonical C++ declaration or adjacent local-definition contract, and normal Python docstrings/JS JSDoc. Generated functions obtain their documentation from the authoritative API contract. Deduplicate declarations/definitions and instantiations; compiler-generated implicit functions and third-party code are outside the authored set.

Use one brief sentence of at most 25 prose words, marked `@brief` in C++. Limit a function contract to 100 prose words by default. Add only caller-relevant information absent from the signature: units/bounds, ownership, borrowing/invalidation, effects, errors, caller obligations, thread/GIL/JS-thread rules, cancellation/partial effects, or protocol quirks. Link a shared invariant rather than duplicating it. A necessary budget exception must identify one symbol and a reviewed reason. Preserve required contract facts; do not truncate documentation to pass a limit.

Use parameter/template/return tags where they add information; keep tags complete and valid when used. Avoid descriptions that repeat names, types, or defaults. Document `std::expected` failures as results, and exception tags only for actual throws. Reuse identical contracts with resolved `@copydoc`/`@copybrief`, including the intended overload; document changes on overrides. Give callbacks/lambdas an adjacent brief or resolved owning-contract reference.

Use current stable Doxygen, resolve and lock it during bootstrap, and record provenance. Doxygen 1.18.0 was verified as current stable on 2026-10-07. Build HTML and XML under `_build/docs/`; use real build settings and a verified compatible Clang integration where available. Prove C++23 extraction for the API features in use, including constrained templates, overloads, operators, attributes, and explicit-object members if present.

The complete coverage configuration requires `EXTRACT_ALL=NO`, private/static/anonymous-namespace extraction, `WARNINGS=YES`, missing-member/documentation-error/incomplete-tag warnings, `WARN_NO_PARAMDOC=NO`, and `WARN_AS_ERROR=FAIL_ON_WARNINGS`. Keep public navigation separate from internal coverage. Supplement XML with a narrowly scoped compiler-derived authored-callable inventory where Doxygen omits functions. Reuse existing compiler/check tooling and cache unchanged work. Empty or hidden inventories must fail, not imply coverage.

Apply the pinned stop-slop prose policy at revision `8da1f030185bdfe8471220585162991eaeb970e9`. Add deterministic checks for missing/empty briefs, word-budget violations, duplicate contracts, malformed or unresolved references/tags, selected filler phrases, and unused or blanket suppressions. Scope checks to prose while protecting code, identifiers, protocol literals, quotations, and licenses. Review semantic accuracy and necessity separately. Stop-slop provides writing guidance; do not invent a `stop-slop` executable or treat a phrase scan as complete review.

Prove the docs/coverage/slop checks with controlled-negative fixtures for missing public/private/static/lambda briefs, incorrect parameters, unresolved copied overloads, oversized text, filler phrases, and suppressions. Include a positive brief-only case, generated first-party functions, and excluded implicit/third-party functions. Put full generation and uncached compiler inventory in the outer loop; focused cached checks must respect inner/mid budgets. See `docs/documentation.md` for the detailed policy and primary sources.

The public reference now groups types and operations by tmux concept, with
separate internal HTML and complete coverage XML. Search excludes anonymous
namespaces. The [documentation checkpoint](docs/progress.md#domain-reference-checkpoint)
records browser, coverage, generator, and installed-package verification.
Next, make entity pages lead with operations and working examples, place
supporting types alongside their uses, and organize internal components under
their tmux owners. Preserve linked-window relationships and complete callable
coverage while keeping anonymous namespaces out of reader navigation.
The complete implementation objective remains active.

## Justfile and native C++ test suite

Provide a small `cxx/justfile` with a self-listing default and grouped build/test/lint/docs/check recipes, matching the established project conventions. Anchor commands within `cxx/`, use a strict shell, and separate read-only checks from formatting/fixes. Delegate to CMake/Ninja/CTest, locked uv tools, package scripts, and thin `support/check.py`. Define each gate once; do not create another build system or duplicate check graphs. Inner/mid recipes must not hide installs, network work, reconfiguration, or full builds.

Use one pinned GoogleTest suite under `tests/cpp/`, orchestrated by CTest, following the existing native C++ port's pattern. GoogleTest v1.18.0 was verified as current stable on 2026-10-05; resolve and lock the implementation-time stable version. Keep test dependencies out of installed production targets, prevent discovery from spawning servers or producing external effects, fail empty discovery, and time whole commands. Test critical behavior and controlled negatives without redundant fixtures, implementation-mirroring tests, or a second unit framework. Real interoperability and both binding suites remain required.

## Quality, documentation, and packaging gates

Require a line-by-line architectural/name review of every first-party source, binding, API description, generated interface, test helper, and user-facing example introduced for this work. Replace generic names where concrete tmux meaning improves comprehension. Review responsibility boundaries, ownership, duplicated contracts, operation registration, error fidelity, and unnecessary abstractions. Preserve invariant comments and useful reused technical helpers. Do not declare this sweep complete from a filename-only search.

Enforce whole-command test budgets: inner under 5 seconds (stretch under 2), mid under 30 seconds (stretch under 10), and outer under 5 minutes (stretch under 60 seconds); libraries aim for stretch budgets. Keep network, installs, production builds, browser launches, broad corpus scans, and sleeps out of inner/mid loops. Treat waits over one second as structural issues to investigate and replace with readiness/subscriptions where the contract permits. Tag slow tests with a reason and keep them in the outer loop. Fix overruns rather than raising budgets. Benchmarks are separate, with each run under ten minutes and a full sweep under one hour.

Require clean first-party builds with `-Wall -Wextra -Wpedantic`; promote
selected warnings to errors in verification. Run clang-format checks and
clang-tidy with the real compilation database. Keep suppression narrow and
justified; exclude third-party dependencies without excluding our adapters.

Coordinate integrated gates through CTest while keeping native, Python, and
Node suites independently runnable. Add ASan/UBSan checks for core behavior
and binding lifetimes with correct sanitizer-runtime setup. Fuzz untrusted
protocol/parser boundaries using LLVM tooling and retain regression inputs.
Do not count an uninstrumented addon as sanitizer-tested.

Cover linked windows, deletion by another client, stale handles, child exit,
PTY EOF, reconnection, subscriber backpressure, malformed requests, omitted
features, Python/Node shutdown, and resource cleanup. Use deadlines and
observable readiness instead of arbitrary sleeps. No blanket retries,
placeholder passes, zero-test success, or silent skipping of required suites.

Build Doxygen HTML and XML with the brief-contract coverage, word budgets,
warning policy, and stop-slop safeguards specified above. Document ownership,
errors, threading, lifetimes, and compatibility limits when they affect callers.
Keep all generated docs under `_build/`.
Use normal headers unless a separately proven modules benefit justifies more
build complexity.

Provide native install/export checks from an external consumer, wheel/sdist
checks, and npm package checks. Document how language packages discover the
separately installed or explicitly supplied `tmux-cxx` daemon. No source-tree
path assumptions or unsafe implicit server replacement.

Implement `cxx/support/bootstrap.py` and `cxx/support/check.py` as thin entry
points over the actual tools, not a new build system. The check entry point
must offer focused checks and a full verification run with nonzero failure.
Record the commands, selected versions, suite outcomes, and artifact paths.
Keep automation implementation inside `cxx/`; wiring root CI is out of scope.

## Completion evidence

From a fresh checkout and provisioned current Ubuntu environment, demonstrate:

- Independent configure/build/install of `cxx/`, including both bindings,
  without reading parent-tree tmux implementation files.
- Working interactive sessions with supported stock clients and concurrent
  C++, Python, and Node native control over the same C++ server.
- Passing declared C++-client-to-stock-server profiles and older-release
  general-support subsets, with honest limits and connection reports.
- Entity-owned registered operations and a completed line-by-line naming,
  ownership, error, and responsibility review.
- Passing GoogleTest/CTest, pytest, Vitest, Ruff, ty, oxlint, oxfmt,
  tsgolint/type-aware and compiler checks, generation/drift, native
  formatting/analysis, sanitizer, Doxygen coverage/bloat, prose-policy,
  documentation, and installed-package checks.
- Repeated generation and no-op builds without unexplained output changes.
- Explicit, non-destructive behavior for every declared unsupported feature.
- No modifications or generated debris outside `cxx/` in the repository;
  preserve any changes that predated the task.

Keep commits small, coherent, and independently buildable once the initial
build exists. Follow the tmuxp-derived title and `why:`/`what:` convention in
`cxx/AGENTS.md`. Separate mechanical porting from semantic changes. Report
actual verification and remaining failures; never weaken the gates to declare
completion.
