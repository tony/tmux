# Execution ledger: independent tmux implementation

Spec: `../GOAL.md`; plan: `implementation.md`.

Starting state: branch `cpp`, HEAD `d6a84376f`; staged and unstaged diffs
empty; no untracked files. The parent C source revision is
`d1fedcc9a` (resolve its full immutable ID before recording attribution).
There was no `cxx/` implementation at start.

Ruling: keep plans and execution artifacts here instead of the skills'
repository-root defaults. The explicit cxx-only boundary takes precedence.

Ruling: execute the user's detailed implementation objective without another
design-approval prompt. The user has authorized implementation and ongoing
goal work. The supplied objective remains the binding specification.

Pre-flight: both bindings use one native `ServerConnection` and one API
description. Stock tmux traffic and native API requests reach the same server
operations. No independent binding-side server semantics are permitted.

2026-10-05: Read the complete supplied objective and root rules. Host is
Ubuntu 24.04.5 x86_64. Refreshed package lists inside `_build/apt`. Newest
final Ubuntu is 26.04.1; 26.10 is beta. Docker has no running daemon;
unprivileged user namespaces are available. No functional gates have run.

2026-10-05 architecture activation: the current starting state is branch `cpp`, HEAD `d6a84376f`, with the pre-existing untracked `cxx/` scaffold and empty staged/unstaged diffs. Preserved first-party inputs and hashes under `_build/recovery/architecture-start/` and `_build/reports/architecture-start.json`. The complete revised objective is now in `GOAL.md`; documentation/tooling policy is in `docs/documentation.md`.

Ruling: reuse and revise the existing inline implementation plan against the activated architecture. The user supplied the reviewed skeleton as the active objective; further design approval is already covered by that authorization. The full goal remains open.

Ruling: use Clang 23 with libstdc++ consistently for the default build. The locked libc++ headers do not define `std::move_only_function`; a direct Clang/libstdc++ compile probe succeeds. Added a required continuation facility gate instead of replacing the C++23 facility with a custom callback abstraction. Latest stable GCC provisioning and alternate compiler/runtime verification remain open.

Tool repair evidence: the initial full build failed on LLVM LLD's absent ICU 70 runtime and Node-API's qualified registration macro. Pinned the verified Ubuntu runtime archive and GoogleTest 1.18.0 immutable source archive, provisioned them project-locally, and restored full native linking. Node runtime test passed. Python context-manager tests initially failed on None arguments; explicit nanobind None acceptance restored those three existing tests. New Python/Node error-fidelity assertions fail on missing code/context as expected. Native registry compile-contract gate fails on missing entity/registry interfaces before implementation.

2026-10-05 current architecture: removed the central native operation switch and hard-coded stock command executor. Native operations use entity-owned typed descriptions and validated frozen registration. Stock commands have their own typed registration, option parsing, target resolution, and format helpers. The shared facade is `ServerConnection`; errors retain tmux classifications, operation, and observed server identity.

Ownership: the server now owns actual `Session`, `Window`, `WindowLink`, and `Pane` entities. Memberships own session indices. Linked-window tests prove deleting one session preserves a shared window and pane until the final membership disappears. The C++ connection, nanobind, and Node-API products expose link/unlink and materialized window/membership values.

Lifecycle: the HUP-ignoring regression originally failed when session deletion exceeded the 900-millisecond native request deadline. Pane removal now separates PTY disposal from `PaneProgram` termination/reaping, observes pidfds, escalates after 250 milliseconds, and bounds explicit server shutdown at 700 milliseconds. The regression passes and verifies the owned direct child was reaped. A separate controlled daemon-death test exposed a surviving direct child; parent-death KILL now passes that case.

Identity: a connection whose first operation failed originally accepted a replacement daemon and mutated its new session. The controlled restart test failed before the fix. Error replies now pin the observed instance; the same endpoint's replacement rejects the old connection before mutation. This does not yet provide owner-qualified live handles or native capability negotiation.

Functional milestone: the owned shared-server test passes through the C++ CLI, Python, Node Current, and the isolated unmodified Ubuntu tmux 3.4 binary. It covers PTY input/output, a real error, generated/type-checked interfaces, and persistence after connection disposal. Stock evidence remains a narrow command subset; interactive, control, older-release, and reverse-direction baselines are unverified.

Tooling: scoped `just` recipes delegate to CMake/CTest and the thin check runner. Ruff/format/ty and oxlint/oxfmt/oxlint-tsgolint/TypeScript are separate required gates, including invalid consumers. API exposure assertions compile; nanobind generates actual built-module stubs; Node declarations and Python runtime briefs share canonical C++ contracts. Raw bytes preserve invalid UTF-8 and NUL. Node-API now enables its catch-all C++ exception boundary, with a compile-time requirement.

Documentation: Doxygen 1.18 strict HTML/XML generation has zero warnings. Clang 23 inventories 250 native callables using real compile flags and checks that authored native inputs were compiled. Canonical copy references and parameter tags resolve against compiler declarations. Python and Node AST inventories check briefs. Controlled negatives pass for public/private/static/lambda omissions, bad parameters, ambiguous and missing references, budgets, selected filler, suppressions, and duplicated contracts. Positive fixtures extract actual concepts, `std::expected`, and `std::move_only_function`. The pinned stop-slop policy and license are provisioned in the local tool directory. Doxygen's bundled Clang parser is disabled because it cannot parse the required standard-library types; independent Clang coverage remains required.

Verification checkpoint: the configured mid loop most recently passed in 3.289 seconds before the mechanical drain/reaper naming sweep. The documentation command passed within the 60-second stretch budget. Subsequent source changes require fresh checks. Fixtures now keep temporary directories inside the configured C++ build directory and use short owned socket names.

Still open: full native negotiation, runtime exposure/capability validation, entity generation/owner-qualified cursors, terminal/client models and usable interactive behavior, both stock roles and declared release profiles/quirks, metadata/raw/view subscriptions, cancellation and async delivery lifetimes, bounded addon admission, package/install consumers, alternate compiler/runtime and Ubuntu gates, sanitizer/fuzz/analysis gates, and the final full objective audit. `GOAL.md` remains active and complete in scope. No commit, push, tag, publication, or parent-tree edit has occurred.

2026-10-06 protocol and terminal checkpoint: native negotiation declares version, payload bounds, frozen operation identities, effects, and capability requirements. Entity-local connection adapters retain shared C++ validation. The shared reply codec rejects malformed ownership, unknown error classes, invalid UTF-8 failure text, and trailing error bytes before identity pinning. Four adversarial peer cases failed before the codec fix and now pass.

Stock ownership: `AcceptedClientProtocol` owns the wire state bound to one accepted stock client: profile detection, identification, transferred descriptors, mode admission, and output-stream acknowledgement. The event loop owns its socket. Native and stock states occupy separate transport variants. Real tmux 3.4 and 3.7 clients pass detached creation, listing, and renaming. Controlled regressions prove late mode flags and a second command during output acknowledgement cannot reach mutation. Release identity remains unknown from framing alone; full control mode, reverse-role, and older-release support remain open.

Terminal ownership: pinned external libvterm 0.3.3 supplies retained parser/screens through a C++ owner. Tests cover chunked UTF-8/CSI, cursor replies, alternate-screen restoration, bounded history, resize, and explicit callback/reply-capacity failure. A real PTY supplies a cursor-query response and copied pane text to the bindings. Owner-qualified text and parser freshness remain distinct from raw output and metadata revisions. Reflow, client composition, full terminal fidelity, and exposed pane geometry remain open.

Input and children: the bounded program-input queue preserves nonblocking write remainders and earlier terminal replies. The 64-KiB real-program transfer failed before the queue fix and passes now. Unexpected external collection relinquishes child ownership and retains an unknown exit status; direct-child signals use pidfd when available. Sole child-reaper/process-group ownership remains a caller obligation. Broader descendant cleanup and asynchronous failure delivery still require proof.

Verification: the configured mid loop passed in 3.669 seconds, including 21 native tests, 24 pytest cases, and the genuine Node scenario on Current and LTS with one addon. Ruff/ty, oxlint/oxfmt/tsgolint, compiler type checks, formatting, and generation drift remain independently required. Strict documentation passed in 49.808 seconds with 329 compiler-inventoried callables, language AST checks, and controlled probes. Clang-tidy checked 60 authored/generated translation units in 26.582 seconds and proved a controlled division error remains fatal; nonfatal warnings still need review. Reports retain complete output under `_build/reports/`.

Installed native evidence: the exported server target creates a real PTY pane, reads copied terminal text, deletes the session, and shuts down through an independent CMake consumer. This does not establish fresh source-distribution, wheel, or npm products. Locked just 1.58.0 now provisions locally and lists the scoped recipes. Other tool records retain their 2026-10-05 resolution date.

The complete goal remains active. Remaining gates include runtime exposure/public reports, live handles and subscriptions, cancellation and bounded binding lifetimes, usable multiplexing and both stock roles, installed language products, alternate compiler/current-Ubuntu verification, instrumentation/fuzzing, and the complete line-by-line architectural audit. The current sanitizer build covers native targets only so far. An independent review of the implemented terminal/protocol/lifetime slice is in progress. Root staged/unstaged diffs remain empty with only `cxx/` untracked; no parent-tree or publication change has occurred.

## 2026-10-06: Pane servicing and instrumented products

Pane I/O now belongs to `src/pane/io.cpp`. One readiness pass shares separate 64-KiB read/write allowances across every nested flush; operations admit input without performing writes. Controlled regressions failed for both original budget defects before the fixes. Additional cases verify exact patterned EAGAIN writes, queue-pressure reply ordering, and EOF admission closure. Removing EOF closure deliberately fails its regression; restoring it passes. The independent reviewer confirms both budget findings resolved and found no Critical or Important regression from the move.

The short-read socket fixture proves the byte allowance. Real-PTY SHA256 verification checks exact patterned input delivery. Full queue/reply pressure remains socket-fixture evidence. Malformed-envelope cases now include invalid UTF-8 and reuse one compiled connection with a different valid owner to prove rejection precedes pinning.

| Gate | Result | Complete gate command |
|---|---|---:|
| Native/language/type/format/generation mid loop | PASS | 6.263 s |
| Strict documentation and negative probes | PASS; 341 C++ callables, zero Doxygen warnings | 52.885 s |
| Clang-tidy and fatal negative probe | PASS; other diagnostics retained for review | 33.055 s |
| ASan/UBSan native/Python/Node and fault probes | PASS | 5.406 s |

The compiled suites contain 26 native tests, 25 pytest cases, and real-server Vitest coverage on Node Current/LTS. Native code, both bindings, nanobind, and libvterm use coherent instrumentation. Matching shared-runtime loading is explicit; fixture environments prevent injection into unrelated shell programs. Empty Node hosts and a Vitest fixture without our addon reproduce two external leaks. Narrow OpenSSL/Rolldown leak suppressions leave first-party memory, overflow, and leak probes fatal.

Compiler documentation coverage previously merged independent executable entrypoints under Clang's shared `main` identity. A failing-then-passing regression now preserves both entries. The isolated sanitizer fault executable retains documentation/format coverage and has one named analyzer exclusion for its intentional defects.

The full product objective remains active: interactive/client/layout behavior, complete stock roles and older subsets, public reports, runtime exposure validation, subscriptions/cancellation/bounded binding lifetimes, installed language consumers, alternate compiler/current-Ubuntu verification, fuzzing, and the final full audit are unfinished. Repository isolation and publication state remain unchanged.

2026-10-06 public catalog checkpoint: a shared generator emits compile assertions and the immutable operation catalog from the exposure description and entity-owned metadata. The installed connection archive exports it without a language-runtime dependency. Startup validates required identities, names, effects, and capability references before freezing lookup and opening sockets. Four deliberately mismatched descriptions fail the focused test; omitting the actual pane-text registration stops the daemon before readiness or socket creation in 0.0014 seconds. The source is restored and the shared-server suites pass.

Compiler documentation coverage now includes the exact generated exposure file and fingerprints its contents. The generated-function probe failed before that inclusion and passes after it. Fresh checks pass: mid 4.663 seconds, strict documentation 56.238 seconds with 344 native callables and zero Doxygen warnings, analysis 36.050 seconds with other diagnostics retained, and sanitizer suites/probes 5.318 seconds. The configured suites contain 27 native tests, 25 pytest cases, and real-server Node Current/LTS coverage. The installed native consumer successfully calls the catalog and creates/observes/removes a PTY-backed session.

This completes the startup exposure-validation slice. Public capability reports, full protocol/product behavior, language packages, broader lifetimes, compiler/platform checks, fuzzing, and the final audit remain open. Independent review of this slice is pending.

## 2026-10-07: Current tools and terminal hardening

Explicit resolution now records Doxygen 1.18.0, CMake 4.4.4, LLVM 23.1.3,
Python 3.14.8, Node Current 26.11.0, Node LTS 24.21.0, npm 12.2.0,
Graphviz 16.1.0, Ruff 0.16.10, and ty 0.0.85. The lock encoder preserves
nested libvterm backport provenance; a focused tooling test round-trips the
complete lock. GCC 16.2 is the current upstream stable release, but a matching
project-local Ubuntu package remains unprovisioned. Ubuntu 26.04.1 is the
newest final release; 26.10 remains beta at this checkpoint.

Terminal fuzzing exposed four distinct libvterm boundaries: encoded C1
controls could move the cursor before the screen, large cursor movements could
overflow coordinates before clipping, an oversized OSC number could wrap into
a recognized command, and REP before any graphic character could loop without
progress. Exact Vim fixes cover the control-width and REP defects. Two
C-linkage functions implemented in C++23 saturate untrusted coordinate and OSC
arithmetic before the generated external C call sites apply libvterm bounds.
Provisioned dependency sources remain unchanged. Four retained inputs reproduce
the defects, and the sanitizer corpus replays them on every fuzz run.

| Gate | Result | Complete gate command |
|---|---|---:|
| Native/language/type/format/generation mid loop | PASS | 11.862 s |
| Doxygen 1.18 and documentation probes | PASS; 357 C++ callables, zero warnings | 17.639 s |
| Clang-tidy and fatal negative probe | PASS; retained diagnostics remain reviewable | 59.944 s |
| ASan/UBSan/LSan suites and fault probes | PASS | 6.663 s |
| Three sanitizer fuzz targets, 2,000 runs each | PASS | 2.479 s |
| Clean installed native consumer | PASS | session, terminal, catalog, and shutdown exercised |

The verification sandbox denies the socket-buffer controls used by pane-I/O
fixtures and prevents LeakSanitizer from inspecting traced processes. Final mid,
sanitizer, and fuzz results ran outside those restrictions with leak detection
active. The installed libvterm archive contains both C++ arithmetic functions,
and a clean external consumer links and runs against that archive.

The complete goal remains active. Client entities, interactive attachment,
layouts and splits, control mode, the reverse stock role, public compatibility
reports, subscriptions and recovery cursors, asynchronous binding lifetimes,
installed Python and Node products, GCC/current-Ubuntu execution, and the final
line audit remain open.

## 2026-10-07: Role-specific stock adapters

The accepted-client adapter is `AcceptedClientProtocol`. It owns detection,
identification, mode, and stream state; the server event loop owns its socket.
Shared tmux declarations
now cover host-ABI payloads, the active message catalog, and ordered legacy and
modern identification. `StockCommandExchange` owns one outbound command's wire
state without sharing accepted-client lifecycle.

`StockServerConnection` selects an explicit profile, opens fresh bounded
command sockets, and obtains release evidence from the connected server through
`#{version}`. Its public surface no longer accepts arbitrary argv. The first
reverse operation, `session.list_names`, lives under `session/operations/`,
owns fixed command construction and bounded parsing, and contributes its
`list-sessions` spelling through the session component's validated reverse
catalog. This preserves the entity hierarchy and prevents undeclared commands
from bypassing operation policy.

Real tmux 3.4/legacy and 3.7/modern server pairs pass release verification and
the typed session-name query. Both crossed profile pairs are rejected, after
which the same owned servers accept the declared profiles. A live timeout was
traced to stock stdout/stderr streams: streams 1 and 2 end at `MSG_EXIT` and do
not receive `MSG_WRITE_CLOSE`. A failing scripted case now models that rule,
and the message catalog includes the previously omitted active
`MSG_WRITE_DONE` identity.

This completes only the narrow reverse command slice. Broader typed reverse
operations, control mode, older-release subsets, full interactive behavior,
language-visible reverse reports, and the remaining product objective stay
open.

## 2026-10-07: Entity hierarchy and protocol roles

The source tree now gives `WindowLink` its own public and implementation
hierarchy. Entity operations keep their behavior, native adapter, and
registration under `session/`, `window/`, `window_link/`, `pane/`, or
`client/`. `build_server_api_catalogs` is the explicit composition root: it
names entity registrars, validates public native descriptions and command
references, then freezes both catalogs. The server daemon contains no
operation-specific registration or dispatch branch.

The inbound stock adapter is `AcceptedClientProtocol`. It retains profile detection,
identification, command-stream, attach, and detach state while
`AcceptedConnection` owns the socket and queued transport bytes.
`StockCommandExchange` retains the shorter one-command reverse role. Both
message state machines delegate named transitions instead of accumulating
command and stream behavior in one conditional chain. Protocol message
branching remains in each role because it expresses closed wire state, while
tmux command behavior continues through the frozen command registry.

Reverse adapters no longer appear in a central description array. The session
component registers `ListStockServerSessionNames` into a validated
`StockServerOperationCatalog`; the connection composition root freezes it and
derives compatibility commands from it. A focused test proves entity
registration and late-registration rejection. The operation reports that its
multiple live queries can fail if sessions change between identity and name
reads.

The terminal-model review tightened the observation boundary. `ClientView`
composes current retained state, and `record_queued_redraw` records only queue
acceptance. It does not claim transport completion, downstream terminal
parsing, presentation, or historical replay. Raw PTY output, terminal state,
queued redraws, delivered prefixes, and client views remain distinct.

Fresh verification passes: the incremental build completed in 3.05 seconds;
the focused protocol/catalog suite passed eight tests; all 15 owned tmux 3.4
and 3.7 compatibility cases passed in 0.44 seconds; the complete mid gate
passed in 5.193 seconds; and strict Doxygen/compiler/language documentation
passed in 8.132 seconds. Restricted execution could not create tmux sockets or
spawn ripgrep from Node, so the stock and complete documentation results ran
outside that sandbox. The complete product goal and final full line audit
remain open.

## 2026-10-07: Layout ownership and terminal boundaries

`Window` now owns a recursive left-right or top-bottom pane layout. `SplitPane`
and `ListPanes` live with the pane operations and are exposed through the same
C++, Python, and Node catalogs. The pane component also registers
`split-window` and `splitw`; the transport loop contains no operation-specific
branch. Real tmux 3.4 and 3.7 clients pass horizontal and vertical splitting.

The `latest` size policy applies a client offer to the complete candidate
layout. It preserves recursive pane minima, distributes same-axis cells in
stable round-robin order, resizes every pane PTY and terminal, and invalidates
each client viewing the window. Ordinary-client composition still draws only
the active pane without borders, so the layout model is ahead of the current
presentation path.

The terminal review produced separate owners for retained state, client view
selection, and descriptor delivery. `ClientViewRefresh` composes and queues
current-state redraws. `ClientTerminalRouting` applies readiness and routes
active-pane input and output. `ClientTerminal` owns the outer descriptors,
bounded output, and terminal restoration. `PaneProgramInput` names the
program-facing queue. These boundaries keep queue admission, delivered bytes,
downstream terminal interpretation, and presentation as different facts.

The naming sweep also replaced the ambiguous compatibility surface with
`StockConnectionCompatibility` and `ReadStockClientCompatibility`, and the
native codec now uses `NativePayloadReader` and `NativePayloadWriter`. Live
source contains no `DomainError`, central domain dispatcher,
`StockClientConnection`, `ClientIo`, or unqualified `ProgramInput`.

A sanitizer-only terminal-restoration test was flaky because a full PTY can
briefly accept more bytes while the kernel moves data between internal queues.
The fixture now substitutes a nonblocking full pipe for the output descriptor,
making teardown backpressure deterministic. The focused sanitizer case passes
100 consecutive repetitions. Fresh complete gates pass: mid in 4.351 seconds,
analysis in 60.235 seconds, documentation in 91.725 seconds, sanitizers in
6.251 seconds, and fuzzing in 2.071 seconds. Analysis and documentation remain
inside the five-minute outer budget but exceed its 60-second stretch target.

The complete goal remains active. Multi-pane composition and borders, other
size policies, control mode, older named compatibility subsets, broader reverse
operations, subscriptions and recovery cursors, installed language packages,
alternate compiler/current-Ubuntu execution, and the final product audit remain
open.

## 2026-10-07: Multi-pane client view and selection

`ClientView` now consumes a copied `ClientWindowViewSnapshot` containing the
window revision, complete layout geometry, and every pane's terminal snapshot.
It validates identity, bounds, overlap, terminal dimensions, and one active
pane before producing bytes. The redraw places each pane at window coordinates,
derives basic ASCII separators from unoccupied layout cells, and translates
only the selected pane's cursor. Its queued baseline retains window and pane
revisions, so layout, selection, terminal, or viewport changes request a fresh
current-state view without claiming raw-output replay or presentation.

`SelectPane` is operation 20 under `pane/operations/`. C++, Python, and Node
use its typed native adapter. The pane component registers `select-pane` and
`selectp` through the command catalog, with exact `%pane` target parsing shared
with `split-window`. Selection mutates only the owning window, leaves repeat
selection revision-stable, and makes redraw and input routing observe the same
active pane through existing window state.

The focused native selection, registry, and view tests pass. The complete mid
gate passes in 4.255 seconds, including Python, Node Current/LTS, unmodified
tmux 3.4 and 3.7 clients, full two-pane redraw, stock `select-pane`, redraw
after native selection, and input reaching the newly selected pane. The first
documentation run rejected an undocumented private border predicate; after its
brief was added, the strict Doxygen/compiler/language/prose gate passed in
92.306 seconds. Capability-sensitive border glyphs and styles, overlays,
modes, copy mode, control mode, other size policies, and the remaining product
objective stay open.

## 2026-10-07: Protocol roles and named paste buffers

The accepted-client wire state is now `AcceptedClientProtocol`. It owns
identification, connection mode, command-output acknowledgement, attachment,
and detach transitions while `AcceptedConnection` owns the socket and queued
transport bytes and `Server` owns the corresponding tmux `Client`. The reverse
one-command state is `StockCommandExchange`; its shorter lifetime is no longer
hidden by a symmetric `Peer` name. The accepted connection's variant is
`protocol_state`, and its native alternative is `NativeRequestState`.

The terminal-model review supports the same cut. Terminal transport, tmux wire
state, tmux client attachment, retained pane state, per-client composition, and
presentation are distinct responsibilities. Zellij's typed edge routing,
Ghostty's composition and mailbox boundaries, WezTerm's mux/remote-ID split,
and zmx's per-client reassembly all reinforce the current owners. The accepted
protocol now uses a closed variant for identifying, awaiting-command,
command-output, attached, detaching, and closing phases. Descriptors, detected
profile, compatibility, output, and deadlines live only in phases that use
them; the former interacting phase booleans and optionals are gone.

The naming sweep replaced `service` with `route_ready_io`, generic registry
`Entry` records with `Registration`, paste-buffer `data` with `bytes`, and the
generic server `runtime.cpp` file with `daemon.cpp`. Context-qualified names
such as `Server::State`, operation-local `Request` and `Response`, and protocol
`Bytes` remain because their owners supply the missing meaning. The daemon has
no operation-specific dispatch branch. The process CLI now uses a validated,
frozen `ActionRegistry`; session-owned action files parse `create` and `list`,
invoke `ServerConnection`, and declare their usage. `main.cpp` retains process
role selection and daemon-startup syntax without naming either operation.
Focused tests first failed for the missing catalog and usage API, then passed
with duplicate, late, unknown, and malformed selection checks.

`PasteBuffer` is a server-global entity with typed set, read, delete, and
paste-into-pane operations in separate files. The server retains explicit
UTF-8 names and arbitrary bytes, with a 50-buffer and 256-KiB-per-buffer bound.
Paste retains the buffer, maps line feed to carriage return, and atomically
uses the pane's existing program-input queue. The stock registry exposes
`set-buffer`, `paste-buffer`, and `delete-buffer`; real tmux 3.4 and 3.7 clients
pass storage, exact-pane paste, native observation, and deletion.

Compatibility reports now disclose the implemented subset: explicit names,
exact `%pane` paste targets, and the name/count/byte bounds. Automatic buffers,
listing, delete-after, custom separators, raw paste, bracketed paste, and copy
mode remain unsupported. A focused policy assertion failed before these limits
were declared and passed afterward. The documentation gate also rejected one
undocumented paste-name predicate lambda before its minimal brief was added.

After the CLI catalog change, the focused action tests pass in 0.06 seconds,
the inner gate passes in 0.834 seconds, and the mid gate passes in 15.216
seconds. A final cached mid run passes in 5.139 seconds. The documentation
gate passes in 11.591 seconds, analysis in 80.247
seconds, sanitizers in 6.585 seconds, and fuzzing in 2.052 seconds.
The complete goal remains active: control mode, basic copy
mode, automatic buffers and listing, older named compatibility subsets,
subscriptions and recovery cursors, installed language packages, alternate
compiler/current-Ubuntu execution, and the final product audit remain open.

The final terminal fuzz pass found a chunk-sensitive libvterm character-set
case after the CLI work: `ESC`, malformed UTF-8, a DEC GL designation, and
later ASCII produced `r` as one write and U+23BC across three writes. The
eight-byte input now has a focused native regression and retained corpus seed.
The generated libvterm correction uses one streaming UTF-8 decoder, then maps
decoded ASCII through the active GL set. All 12 terminal-state tests pass, and
the rebuilt three-target sanitizer fuzz gate passes in 2.190 seconds.

The accepted-client phase regression first proved that a raw client could send
`new-session` after `attach-session` reached `MSG_READY`; the server created the
session and returned an exit frame. The closed variant rejects that transition
before command lookup. The focused Python suite now passes all 51 cases in
1.25 seconds while preserving stock attach, resize, detach, and command-output
behavior.

After the phase change, the inner gate passes in 0.200 seconds and the mid gate
in 4.413 seconds. The rebuilt sanitizer suite passes in 7.001 seconds, fuzzing
in 2.082 seconds, full C++ analysis in 68.224 seconds, and strict documentation
in 109.571 seconds.

## 2026-10-07: Guarded stock control subset

The first control-mode slice now accepts unmodified single-`-C` clients from
the tmux 3.4 and 3.7 fixtures. The packed startup command uses guard flag zero;
later newline commands use flag one. Matching `%begin` and `%end` or `%error`
records carry wall-clock time and one daemon-wide 32-bit command sequence.
Blank input drains guarded output before the socket exit message, allowing the
stock client to emit its own final `%exit`.

Control behavior has its own `protocol/tmux/control/` hierarchy.
`control::Channel` owns transferred descriptors, nonblocking flag restoration,
partial input, ordered output, and capacity bounds. `control::CommandSequence`,
`CommandOrigin`, and `CommandOutcome` model the guard contract without boolean
switches. The command-line subset and result formatting have separate files.
`AcceptedClientProtocol` retains only the surrounding closed phases: awaiting
the control startup command, active control mode, and draining final output.
Registered command behavior remains in entity-owned adapters behind the frozen
command registry.

The subset accepts one registered command per line with quotes and escapes. It
rejects groups before effects and declares its 64-KiB line/read allowance,
1000-argument limit, 128-command turn limit, 64-KiB write allowance, and 1-MiB
output backlog. Configuration grammar, asynchronous commands, attachment and
session switching, pane output, notifications, pause/continue, subscriptions,
and wait-exit remain unsupported.

Identification now accumulates client flags across validated frames. Single
`-C` is the only admitted control transport. Echo-disabled `-CC`, `no-output`,
`pause-after`, and `wait-exit` close during identification before the initial
command can run. Raw controlled negatives failed before the admission fix and
now pass. Unmodified tmux 3.4 and 3.7 `-CC` clients also close without creating
their requested session, while both single-`-C` clients retain their guarded
command behavior.

Exact stock-server probes showed that tmux 3.4 and 3.7 both close an unattached
control client after its startup command. This implementation deliberately
keeps the limited unattached channel open for later registered commands.
`unattached_control_channel_stays_open` now exposes that fidelity-changing
behavior through compatibility reports. Its policy test failed before the
declaration and passed afterward. A grouped `new-session` integration case
also proves rejection precedes server mutation.

| Gate | Result | Whole command |
|---|---|---:|
| Focused supported/rejected control cases | PASS; 8 cases | 0.30 s |
| Inner | PASS | 0.225 s |
| Mid native/language/type/format/generation suite | PASS | 4.668 s |
| ASan/UBSan/LSan suites and negative probes | PASS | 6.837 s |
| Three sanitizer fuzz targets, 2,000 runs each | PASS | 2.098 s |
| Clang-tidy and fatal negative probe | PASS | 69.325 s |
| Doxygen/compiler/language documentation | PASS; 734 callables, zero Doxygen warnings | 121.120 s |

The restricted documentation attempt reached the final Node source inventory
before `spawnSync rg` was denied. The exact gate passed outside that restriction.
The complete goal remains active: full control attachment, notifications and
pane-output continuity; older named support subsets; broader reverse
operations; copy mode and remaining multiplexer behavior; subscriptions and
recovery cursors; installed language packages; alternate compiler/current-
Ubuntu execution; and the final product audit remain open.

## 2026-10-08: Control attachment observations

The accepted inbound state remains `AcceptedClientProtocol`; there is no
`StockClientConnection`. `AcceptedConnection` owns the socket and queued
transport bytes, `AcceptedClientProtocol` owns the tmux wire phases, and
`Server` owns the corresponding `Client`. The reverse adapter remains
`StockServerConnection` because it owns endpoint policy, release evidence, and
fresh outbound command connections. These unequal roles do not share a
generic connection abstraction.

Committed session observation now uses typed `SessionCreatedEvent`,
`SessionRenamedEvent`, and `SessionClosedEvent` values. `ServerEventJournal`
owns a bounded sequence of committed records, while `ServerEventReader`
validates owner-qualified cursors. Create, effective rename, and removal append
events only after mutation commits; a same-name rename remains revision-stable
and emits no event. The journal retains 4,096 records. A lagging or wrong-server
cursor returns a typed error rather than silently skipping history.

Control delivery has two explicitly different baselines.
`SessionNotificationFeed` translates committed metadata events into
`%session-renamed` and `%sessions-changed` records. `SelectedSessionOutputFeed`
owns the attached session relationship and one raw-output cursor per linked
pane. Attachment and session switching establish current pane tails, so they
do not claim historical raw-output replay. Pane bytes preserve order within
each pane and control-channel enqueue order, without claiming reconstructed
cross-pane chronology. A metadata gap closes this limited control connection;
snapshot resynchronization, pause/continue, subscriptions, and the remaining
notification catalog are still unsupported.

The expanded real-client test initially failed for tmux 3.4 and 3.7 while
waiting for `%session-renamed`. After the committed-event path was added, both
versions passed attach and switch notices, selected-session output filtering,
rename and catalog notifications, and session-removal detachment while the
control channel remained usable. The guarded-command test then exposed a test
assumption: tmux correctly queued the asynchronous rename notification after
the command's `%end`, in the same read. The retained assertion now proves that
ordering explicitly.

The line audit replaced generic transition and observation names with
role-specific terms and retained operation behavior in entity-owned adapters.
Live source contains no `DomainError`, central domain dispatcher, or
`StockClientConnection`. Final gate evidence for this slice is recorded after
fresh verification below.

| Gate | Result | Whole command |
|---|---|---:|
| Mid native/language/type/format/generation suite | PASS | 4.692 s |
| ASan/UBSan/LSan suites and negative probes | PASS | 7.749 s |
| Three sanitizer fuzz targets | PASS | 2.136 s |
| Clang-tidy and fatal negative probe | PASS | 69.277 s |
| Doxygen/compiler/language documentation | PASS; zero Doxygen warnings | 8.679 s |

The complete goal remains active. Other control notifications,
pause/continue, subscriptions and snapshot recovery, copy mode, named older
release subsets, broader reverse operations, installed language packages,
alternate compiler/current-Ubuntu execution, and the final product audit
remain open.

### Native pull observation

`ObserveSessions` now returns one copied session catalog and the first event
after that atomic boundary. `ReadServerEvents` continues the cursor
immediately; `WaitServerEvents` uses an operation-owned continuation and a
1-to-750-millisecond deadline. Python releases the GIL for these operations,
and Node exposes the same C++ behavior through promises. Neither binding owns
event semantics.

The native event decoder now accepts the requested cursor as part of its
contract. It rejects a wrong cursor owner, a first record after the requested
position, a discontinuity, sequence exhaustion, or a following cursor that
does not exactly follow the returned records. Entity-local adapters also
compare observation cursors with the server identity pinned by the reply
envelope. A focused C++ test first failed to compile because the decoder lacked
the cursor contract. The malformed-reply suite then failed only the new
wrong-owner case, with 44 existing cases passing. Both negatives pass after
the boundary checks.

The sanitizer build exposed test-process startup as the reason the former
62-case Python CTest entry exceeded its unchanged five-second limit. The same
tests now run as server, protocol-compatibility, and tooling entries with the
same timeout; no case was removed and no limit was raised. The restricted
sandbox still rejects the owned socket-buffer fixture and LeakSanitizer
finalization under ptrace. Exact unrestricted gates pass.

| Gate | Result | Whole command |
|---|---|---:|
| Protocol compatibility suite | PASS; 45 cases | 1.96 s |
| Inner native suite | PASS; 70 cases | 0.343 s |
| Generated-interface drift | PASS | 0.852 s |
| Mid native/language/type/format/generation suite | PASS | 11.487 s |
| ASan/UBSan/LSan suites and negative probes | PASS | 12.081 s |
| Three sanitizer fuzz targets | PASS | 3.013 s |
| Clang-tidy and fatal negative probe | PASS | 145.356 s |
| Doxygen/compiler/language documentation | PASS; zero reported failures | 16.908 s |

This remains a bounded pull API. Callback subscriptions, cancellation of an
admitted wait, and automatic snapshot recovery after a journal gap remain
open.

## 2026-10-08: Release and package audit

The fresh release preset configures with locked Clang 23, builds, and passes
all 75 CTest entries in 3.09 seconds. A separate install prefix supplies an
external CMake consumer that creates a PTY-backed session, reads retained
terminal state, removes the session, and shuts down. That consumer passes with
locked Clang 23 and Ubuntu GCC 13. A stock Clang 18 invocation fails in the
public `std::expected` headers because it selects an older standard library;
the exported package does not yet diagnose that unsupported combination.

The Python wheel builds and installs into a fresh Python 3.14 environment with
no source import path. Its installed extension and packaged daemon pass a real
create, input, output, and removal flow. The source distribution is not
independently buildable: configuring a wheel from the archive fails because
the locked libvterm sources live under excluded `_build/` state. The 44 MiB
archive also contains 1,420 `node_modules` entries despite the intended
exclusion. These are release blockers; the passing wheel does not mask them.

The npm tarball contains only the CommonJS loader, declarations, addon, and
package metadata. The same packaged addon passes a real server flow on locked
Node 26.11 and Node 24.21. A normal fresh offline install still requests
`node-addon-api`, although the prebuilt addon does not load that package at
runtime. Dependency classification and the fresh-install gate remain open.

Current GCC 16.2 and current-Ubuntu execution remain unverified because the
declared project-local GCC compiler is not provisioned. Packaging fixes,
installed positive and negative type consumers, standalone source builds, and
the complete platform matrix remain required.

### Vocabulary follow-up

The second line audit found one substantive domain leak after the accepted
client rename. `ServerEvent*` currently contains only session create, rename,
and close facts, while `ServerEventReader::observe_sessions` crosses the
server/session boundary. It should become a session-owned event vocabulary
before subscriptions are designed. The same sweep found four smaller
placement/name corrections: stock-only `ClientLifecycle`, `pane/io.cpp`,
`pane/resize.cpp`, and POSIX descriptor/error helpers under `connection/`.
Native Unix-socket request I/O also belongs beside connections rather than
native framing. These are recorded as a proposal in `implementation.md`; no
production rename has been made in this review step.

## 2026-10-08: Session-owned observation vocabulary

Session observation now lives entirely in the session domain. `SessionEvent`,
`SessionEventCursor`, `SessionEventRecord`, `SessionEventBatch`,
`SessionEventJournal`, and `SessionEventReader` replace the generic server
names. `ReadSessionEvents` and `WaitSessionEvents` keep native operation IDs 26
and 27 while exposing `session.read_events` and `session.wait_events` through
C++, Python, and Node. The codec retains its numeric event tags and moves only
to session-specific names.

The compile-contract negative changed the native tests to the accepted paths
and symbols first. The build failed on absent
`session/session_event_journal.hpp` and
`protocol/native/session_event_codec.hpp`, then passed after the journal,
reader, codec, operations, registration, exposure schema, adapters, and
generated declarations moved together. A source sweep finds no old
`ServerEvent*` or server-event operation names outside historical progress and
the completed plan item.

The first mid rerun rejected Python export ordering. Ruff fixed the canonical
source export list. The next rerun reached the previously recorded ty failure:
one tooling-test literal inferred a nested invariant dictionary narrower than
`dict[str, object]`. Giving that fixture its intended annotation makes the
independent ty gate pass without changing bootstrap behavior.

| Gate | Result | Whole command |
|---|---|---:|
| Session-event compile-contract negative | PASS; failed on both absent accepted headers | 0.201 s |
| Native inner suite | PASS; 70 cases | 0.260 s |
| Default build with both bindings and regenerated interfaces | PASS | 19.324 s |
| Mid native/language/type/format/generation suite | PASS | 5.723 s |
| Doxygen/compiler/language documentation and controlled negatives | PASS | 115.476 s |

Evidence applies to parent HEAD `d6a84376f` with the pre-existing untracked
`cxx/` implementation and this uncommitted slice. The complete goal remains
active. The next ready vocabulary task renames stock-only `ClientLifecycle` to
`StockClientLifecycle`; pane filenames, the POSIX boundary, and native request
transport placement remain open after it.

## 2026-10-08: Concrete lifecycle and I/O boundaries

The remaining vocabulary corrections now describe their actual owners.
`StockClientLifecycle` translates accepted stock-client traffic into the
server-owned `Client` model. Pane implementation files name PTY servicing and
terminal resizing directly. Reusable descriptor ownership and errno capture
live under `platform/posix/`; `errno_error` snapshots errno before allocating
its contextual message.

`NativeRequestTransport` now derives the private native endpoint and owns one
request's connect, readiness, send, and receive work. `NativeServerChannel`
owns that transport while retaining negotiation and pinned-server identity.
The native protocol directory retains framing, payloads, handshakes, reply
envelopes, and the session-event codec; it no longer performs socket I/O.

Each placement change had a controlled compile-contract failure before its
implementation moved. The stock lifecycle build rejected the accepted header,
the pane build rejected both accepted filenames, the POSIX build rejected the
accepted ownership header, and CMake rejected the accepted native transport
source. Restoring each source under its intended owner made the same focused
build pass. A source audit finds no former production paths or unqualified
names outside historical progress and completed checklist text.

| Gate | Result | Whole command |
|---|---|---:|
| Stock-lifecycle compile-contract negative | PASS; missing accepted header | 0.496 s |
| Pane-filename configure negative | PASS; missing both accepted sources | 0.503 s |
| POSIX-boundary compile-contract negative | PASS; missing accepted header | < 0.1 s |
| Native-transport configure negative | PASS; missing accepted source | 0.69 s |
| Default build with Python and Node extensions | PASS | 0.87 s |
| Native inner suite | PASS; 70 cases | 0.234 s |
| Mid native/language/type/format/generation suite | PASS | 4.767 s |
| Doxygen/compiler/language documentation and controlled negatives | PASS | 113.461 s |

Evidence applies to parent HEAD `d6a84376f` with the pre-existing untracked
`cxx/` implementation and this uncommitted slice. The complete goal remains
active. All five prerequisite vocabulary corrections are complete; the next
ready work is the subscription, cancellation, and recovery contract.

## 2026-10-08: Scoped session event streams

`SessionEventStream` now owns one atomic `SessionObservation`, its advancing
cursor, unread records from the current batch, cancellation, and replacement
snapshot recovery. Closing a stream interrupts an admitted native receive
through `std::stop_token` without destroying persistent sessions. One stream
serializes cursor consumption and returns an explicit `SessionEventGap` before
continuing from the replacement observation.

Python exposes synchronous context-managed stream reads and releases the GIL
during each bounded wait. Its typed `AsyncSessionEventStream` adapter leaves the
event loop responsive, rejects overlapping reads, supplies async iteration and
context management, and closes its observer before propagating task
cancellation. Node performs native waits on an async worker, rejects
overlapping reads, exposes a pull-driven `AsyncIterable`, preserves an
`AbortSignal` reason, and supports asynchronous disposal. Its public boundary
rejects waits outside 1 through 750 milliseconds with `RangeError` before
crossing into C++; the focused test first received the native
`invalid_argument` error and then passed with facade validation. Generated
declarations cover the Node stream item variant, options, methods, and
subscription return type; ty checks the Python async facade. The Python package
keeps connection scheduling and session-stream scheduling in domain-named
modules. Node keeps its stream facade in `session_event_stream.cjs`; both
package entry points only compose the public surface.

| Gate | Result | Whole command |
|---|---|---:|
| Native admitted-receive cancellation | PASS | 0.03 s |
| Python sync/async session streams | PASS; 20 real-server cases | 0.89 s |
| Node Current and LTS real-server streams | PASS | 0.77 s |
| Mid native/language/type/format/generation suite | PASS | 5.249 s |
| Doxygen/compiler/language documentation and controlled negatives | PASS | 7.898 s |
| Clang-tidy and fatal negative probe | PASS | 75.564 s |
| ASan/UBSan native, Python, Node, and fault probes | PASS | 9.422 s |

The real-server binding tests cover atomic baselines, ordered delivery,
replacement-snapshot recovery after 4,097 mutations, continued delivery,
event-loop progress, async iteration, overlapping-read rejection, close, and
caller cancellation. Callback delivery, reconnection, resumable cursors, and
bounded push queues remain open. The complete goal remains active; no
parent-tree or publication change has occurred.

Fresh package evidence covers the new facades. The first isolated offline
wheel build failed after native compilation because stub generation invoked
Ruff without declaring it in the PEP 517 environment. Adding the already
locked Ruff version to `build-system.requires` made the same build pass. The
wheel contains `server_connection.py` and `session_event_stream.py`; a fresh
environment with isolated imports used the installed asyncio stream to create,
rename, observe, close, and remove a real session. An npm pack dry run contains
the CommonJS stream module beside the loader, declarations, addon, and package
metadata. Existing source-distribution and npm dependency-classification
blockers remain open.

## 2026-10-08: Self-contained language packages

The Python source distribution now owns every input required to rebuild its
wheel. It includes the locked upstream libvterm archive under `third_party/`;
CMake verifies the recorded SHA-256 digest and extracts the source into each
build tree. Python and Node binding switches are independent, while normal
development presets still build both. The Python package build disables only
the Node adapter and test targets that do not belong in its wheel.

Scikit-build-core's explicit inclusion mode lets the sdist retain the complete
authored source graph while removing `node_modules` and build state. Shared C++
binding briefs now have a language-neutral generator, so a Python build no
longer invokes `oxfmt` through the TypeScript generator. The prebuilt npm
artifact keeps `node-addon-api` as a development dependency and declares no
runtime packages.

The package contract first rejected the 46.2 MB source archive, its 1,420
`node_modules` entries, and its missing libvterm input. After the correction it
emits a 519,140-byte source archive with 324 members and no `node_modules`.
It rebuilt a wheel from the extracted sdist with package indexes disabled,
installed and imported that wheel in a fresh environment, packed the Node
addon, installed it from an empty offline npm cache, and loaded its native
`ServerConnection` export. Ty and TypeScript then accepted the positive
installed-package consumers and rejected invalid arguments, assignments, and
missing members with the required diagnostics.

| Gate | Result | Whole command |
|---|---|---:|
| Python sdist rebuild and fresh wheel import | PASS | included below |
| npm empty-cache install and native-addon load | PASS | included below |
| Installed Python and Node positive/negative types | PASS | included below |
| Combined offline package contract | PASS | 58.292 s |
| Mid native/language/generation suite | PASS | 5.310 s |
| Doxygen/compiler/language documentation | PASS | 121.725 s |
| ASan/UBSan/LSan suites and negative probes | PASS | 9.477 s |
| Ubuntu GCC 14.2 configure and full build | PASS | 58.68 s |
| Ubuntu GCC 14.2 configured tests | PASS; 76 cases | 4.03 s |

The GCC build exposed two signed/unsigned geometry comparisons in client-view
validation. A controlled `-Werror=sign-compare` build failed on both sites;
explicit conversion after the existing nonnegative bounds checks restored the
Clang and GCC builds. The warning is now a first-party build error.

Daemon discovery, current GCC, and current-Ubuntu verification remain open.
The complete goal remains active.

## 2026-10-08: Standalone source and install consumer

The standalone gate copies authored inputs without `_build`, `.venv`,
`node_modules`, or Python caches. It restores the locked Node development
dependencies from the offline project cache, configures the ordinary release
build with both bindings explicitly enabled, and compiles every configured
first-party production and binding unit from the copied tree. Installed CMake
metadata must not retain that copied source path.

The initial clean configure rejected the absent `node-addon-api` headers rather
than silently disabling Node. The first external consumer then failed to
compile because an old build artifact called the removed `Server::instance()`
spelling; after changing the source-controlled fixture to
`Server::server_instance()`, its stale exact operation-count assertion failed.
The final consumer checks the nonempty public catalog and exercises installed
session creation, terminal observation, session removal, and bounded shutdown.

A controlled consumer exit of 9 made the gate fail after installation and
adapter loading. Restoring its success exit made the same 33.675-second gate
build `tmux-cxx`, the nanobind extension, and the Node-API addon; install the
native libraries, executable, headers, libvterm license, and CMake package;
load both copied-tree adapters; and run the external installed consumer.
Daemon discovery remains a separate public lifecycle decision.

The first documentation run rejected the installed consumer because the
authored-source catalog included it but the development compilation database
did not. The catalog now names installed consumers explicitly. The compiler
inventory parses them with the project's configured C++23 flags, Doxygen
includes them, and clang-tidy analyzes them separately; their real build still
uses only the installed package. The documentation cache negative uses the
same record set, preventing the gate from silently dropping this boundary.

| Gate | Result | Wall time |
|---|---|---:|
| Standalone source, install, adapters, and native consumer | PASS | 33.675 s |
| Formatting | PASS | 0.396 s |
| Mid native/language/type/generation suite | PASS | 5.059 s |
| Documentation coverage and controlled negatives | PASS; 861 callables | 7.844 s |
| clang-tidy and fatal negative probe | PASS | 65.356 s |
| Offline installed package consumers | PASS | 34.382 s |

## 2026-10-08: Immutable runtime catalogs

Four extension boundaries now distinguish construction from runtime use.
`OperationRegistry`, `CommandRegistry`, `ActionRegistry`, and
`StockServerOperationRegistry` accept entity-owned registrations only during
startup. Their rvalue-qualified `freeze()` functions consume the validated
entries into `OperationCatalog`, `CommandCatalog`, `ActionCatalog`, and
`StockServerOperationCatalog`. Those catalogs have private construction and no
mutation API. The daemon, accepted-client protocol, native request executor,
CLI, and reverse stock-server adapter receive only the immutable types.

This removes the misleading frozen-registry state from runtime ownership while
preserving typed registration and one operation file per entity behavior.
Session, pane, window, window-link, client, and paste-buffer modules still own
their operations and command adapters. Startup composition verifies duplicate
names, aliases, public operation declarations, command dependencies, and the
nonempty reverse adapter set before any socket accepts traffic. No central
operation switch or generic domain dispatcher was introduced.

Each boundary first failed at compile time when its accepted `freeze()` result
changed from `Result<void>` to the corresponding catalog. The reverse adapter
test also failed until its builder moved into the dedicated registry header.
The focused catalog suite now covers duplicate and late registration, required
public declarations, missing command dependencies, typed execution, unknown
CLI selections, and entity-owned reverse registration.

The sanitizer and fuzz commands now rebuild the instrumented preset before
execution, preventing a source change from being checked against stale
binaries. The package check uses project-owned uv and npm caches and the locked
development environment while rebuilding its wheel from the emitted source
archive. It no longer writes to a user-level cache.

| Gate | Result | Wall time |
|---|---|---:|
| Focused Clang catalog/registry suite | PASS; 12 cases | 0.11 s |
| Mid native/language/type/format/generation suite | PASS | 4.875 s |
| Doxygen/compiler/language documentation and controlled negatives | PASS; 865 callables | 125.815 s |
| clang-tidy and fatal negative probe | PASS | 104.319 s |
| Python lint, format, and type contracts | PASS | 0.321 s |
| Node lint, format, and type contracts | PASS | 2.235 s |
| Deterministic generated-interface drift checks | PASS | 0.613 s |
| Offline installed package consumers | PASS | 30.611 s |
| Standalone source, install, adapters, and native consumer | PASS | 43.942 s |
| GCC configure and complete current-tree build | PASS | 17.291 s |
| Focused ASan/UBSan catalog/registry suite | PASS; 12 cases | 0.024 s |
| ASan/UBSan bounded fuzz replay | PASS; 6,000 total runs | 1.7 s |

The managed runner currently denies the `ptrace` operation LeakSanitizer needs,
Unix socket binding, and pipe-capacity changes. The strict sanitizer and fuzz
gates therefore remain unverified under LSan here. The current GCC test run
passed 65 of 71 native cases; the other six stopped at those denied syscalls,
and the daemon-backed Python and Node cases could not start. The strict gates
remain unchanged. Daemon executable discovery still awaits its public
lifecycle decision, and the complete goal remains active.

## 2026-10-08: Key tables before pane input

Interactive terminal bytes now pass through a tmux-shaped key-table boundary
before `SendPaneInput`. `ClientKeyInput` owns each client's active table and a
64-KiB pending-input bound, so a prefix remains meaningful when descriptor
reads split it from the following key. `KeyBindingRegistry` validates typed
entity-owned bindings and their native-operation dependencies during startup,
then produces an immutable `KeyTableCatalog` for the event loop. The first
binding lives with `DetachClient` and implements the default `C-b d` behavior;
the input loop contains no detach-specific branch.

The first compile failed because the binding file did not yet exist. The
completed PTY-backed test sends prefix and command in separate readiness turns,
proves root input reaches the pane, proves an unmatched prefix-table key does
not reach the pane, detaches the client, restores its terminal mode, and leaves
the session alive. A second pane-owned binding implements tmux's default
`C-b o`: it resolves the next pane from current layout order at execution, then
invokes `SelectPane`. A selection-change outcome makes terminal routing resolve
the current session, window, and pane again before consuming later bytes from
the same descriptor read. The first `C-b o` compile failed because key routing
did not carry `WindowId`; a later regression failed when same-read input went
to the old pane. The final PTY-backed case sends `C-b o z` together and proves
`z` reaches only the newly selected pane. Upstream `server-client.c` confirms
the implemented unmatched-key transition: retry the root table, reset the
client's table, and consume the key when lookup began in a non-root table.

The final line audit removed the single-field `KeyBindingOutcome` wrapper and
replaced the ambiguous `attached` result with `KeyBindingEffect` values that
name the selected-pane or client-lifecycle change. A focused root-table probe
now proves the documented fallback rather than only the final consume rule.
A controlled one-pane `C-b o` case first failed because the binding reported a
selection change even though `SelectPane` performed no mutation; it now reports
`selected_pane_unchanged`. Composition-root variables name their registry role,
and borrowed operation descriptions explicitly cover runtime catalog lookup.
The final vocabulary sweep calls the binding result an `effect` and names the
private shared-channel consumer as the session-event stream. Catalog adapters
now name action results, command outcomes, and native operation replies directly.

The default `C-b C-b` binding now invokes `SendPaneInput` for the pane selected
at execution. Its first backpressure test failed because routing reset the
client to `root` and surfaced an error. A backpressured binding now retains the
command key and original table for a later event-loop turn; the binding contract
requires that result before effects. Default `C-b %` and `C-b "` bindings invoke
`SplitPane` with left-right and top-bottom layouts. Their focused test first
observed one pane and an unchanged selection, then passed with two successive
typed splits and exactly one selected pane.

| Gate | Result | Wall time |
|---|---|---:|
| Focused Clang key-table and compatibility suite | PASS; 8 cases | 0.007 s |
| Focused GCC key-table and compatibility suite | PASS; 8 cases | 0.005 s |
| Focused ASan/UBSan key-table and compatibility suite | PASS; 8 cases | 0.045 s |
| Full native binary | PARTIAL; 72 of 78 cases | 0.054 s |
| Python lint, format, and type contracts | PASS | 0.288 s |
| Node lint, format, and type contracts | PASS | 2.016 s |
| Deterministic generated-interface drift checks | PASS | 0.587 s |
| Formatting | PASS | 0.476 s |
| Doxygen/compiler/language documentation | PASS; 899 callables | 153.439 s |
| clang-tidy and fatal negative probe | PASS | 99.527 s |
| Offline installed package consumers | PASS | 72.458 s |
| Standalone source, install, adapters, and native consumer | PASS | 88.795 s |
| Live Python, Node, and stock-client integration | ENVIRONMENT-UNVERIFIED; socket bind denied | 2.11 s |
| Strict sanitizer suite | ENVIRONMENT-UNVERIFIED; LSan `ptrace` denied | 0.27 s |
| Bounded fuzz replay | ENVIRONMENT-UNVERIFIED after 2,000 native-protocol runs | 0.47 s |

The six native failures remain the managed runner's Unix-socket and
pipe-capacity denials. The live Python, Node, and stock-client integration gate
is environment-unverified because neither daemon can bind its owned socket.
The strict sanitizer gate is environment-unverified because LeakSanitizer
cannot use `ptrace`; the focused ASan/UBSan execution used `detect_leaks=0`.
Complete key decoding, configurable key tables and bindings, repeat handling,
mode tables, and additional bindings remain open.

## 2026-10-08: Session-owned prefix options

The server now owns a global session `OptionTable`; each `Session` owns local
overrides that inherit from it. The immutable `OptionCatalog` describes
`prefix` and `prefix2`, their session scope, key value type, and tmux defaults.
It is catalog knowledge rather than mutable runtime registration. Compile-time
validation rejects empty or duplicate definitions and incompatible defaults.

`SetSessionOption` owns native identity 28 and the `session_options` capability.
Its request uses a closed `GlobalSessionOptions` or `SessionId` target.
Registered `set-option` and `set` command adapters accept exact `-g` and
`-t target` assignment forms. They resolve textual targets at execution, then
invoke the same operation. The native request retains global assignment and
adds an optional resolved session identity. The initial parser accepts `None`,
one ASCII byte, and `C-a` through `C-z`; it rejects broader key syntax before
mutation. `ClientTerminalRouting` resolves the current session's effective
prefix pair before routing each pending batch. `ClientKeyInput` only asks
whether a key enters the prefix table and contains no option-specific operation
branches.

The first test compile failed because `session/session_options.hpp` did not
exist. The completed test proves default inheritance, local override and
unset, effect-free invalid values and scope, primary and secondary prefix
routing, and pass-through of the replaced default prefix. The compatibility
test first failed against the previous fixed-prefix declaration; the policy
now reports the accepted key grammar and the still-fixed prefix-table bindings
separately.

The targeted command test then failed because the global-only parser rejected
`-t`. The passing test creates two sessions, assigns one inherited global
prefix, overrides only the named session, and proves missing targets and
invalid values preserve both effective tables. A native-protocol case proves
the same closed target alternatives and rejects a truncated session identity
before mutation.

The final sweep removed the option-name list from `SetOptionCommand`; it now
owns only global-or-targeted assignment syntax and leaves supported names and
values to the session `OptionCatalog`. `parse_single_byte_key` names its
limited grammar instead of implying complete tmux key parsing. Compile-time
`control_key('b')` expresses the default and send-prefix binding without
exposing numeric control encoding. Binding briefs name prefix-table keys, so
they remain accurate after changing the configured prefix.

The existing real-client matrix now has tmux 3.4 and 3.7 issue canonical
global and targeted `set-option` plus alias `set` assignments. Both pass
against the C++ daemon.
The resumed runner admitted the socket, pipe-capacity, and LeakSanitizer
operations denied by the earlier managed profile, so fresh current-tree
evidence replaces the prior environment-unverified results without weakening
any gate.

| Gate | Result | Wall time |
|---|---|---:|
| Focused Clang option and compatibility suite | PASS; 5 cases | 0.003 s |
| Focused GCC option and compatibility suite | PASS; 5 cases | 0.003 s |
| Real tmux 3.4 and 3.7 compatibility suite | PASS | 0.950 s |
| Full native binary | PASS; 82 cases | 0.037 s |
| Mid native, Python, Node, generation, and live integration suite | PASS | 5.625 s |
| Strict ASan/UBSan/LeakSanitizer suite | PASS | 28.657 s |
| Native protocol, tmux protocol, and terminal fuzz replay | PASS; 6,000 runs | 1.948 s |
| Doxygen/compiler/language documentation and controlled negatives | PASS | 139.902 s |
| clang-tidy and fatal negative probe | PASS | 73.613 s |
| Offline installed package consumers | PASS | 53.277 s |
| Standalone source, install, adapters, and native consumer | PASS | 45.020 s |

## 2026-10-13: Window creation and membership selection

`CreateWindow` owns native identity 29 and creates a shared window, its first
session membership, and one PTY program at an explicit unused index. Creation
preserves current selection. `SelectWindow` owns identity 30, resolves a live
`WindowLinkId`, changes its owning session's selection, and returns that
session's copied state. Both declare the `window_lifecycle` capability and
have entity-local registrations and native connection adapters. Python and
Node expose the same C++ operations with generated declarations.

`NewWindowCommand` composes creation and selection; `-d` preserves selection.
Its explicit target is `session[:index]`, and an omitted index chooses the
first free index from zero. `SelectWindowCommand` resolves an exact
`session:index` at execution. Names and unsupported syntax are checked before
effects. Selection applies the existing latest-client sizing policy before
committing the membership change. A selection failure after stock creation
retains the created window and program.

The first command test failed because `new-window` was unregistered. Python
and Node then failed because their creation methods were absent. Each passes
with actual PTY traffic. The startup test exposed that a command could declare
only one required operation: freezing succeeded without `SelectWindow`.
`CommandDescription` now borrows an immutable array of every required native
identity, and startup validates every entry. The negative case now rejects
the incomplete catalog. A terminal-size test first observed the new window
at 24 by 80 cells; it now observes the attached client's 10 by 40 cells.

Ruling: Keep creation and selection separate native operations. Stock
`new-window` composes them through explicit operation dependencies; this keeps
session membership ownership visible. Cost if wrong: revise creation's native
contract and both generated language interfaces.

The restored host is Ubuntu 26.04.1. The exact tmux 3.4 fixture initially
failed to load its legacy terminal and utmp libraries. Explicit provisioning
now verifies and extracts those libraries locally, and only that fixture
receives their search path. The unmodified tmux 3.7 reference was rebuilt with
recorded host Autotools and Make versions. The package check also exposed a
missing release configuration and an implicit host compiler. Prepack now
configures its declared preset; Python sdist verification selects locked
Clang explicitly.

Brief checks rejected an oversized generated line and a duplicated creation
contract. The canonical brief is short, and the server declaration references
it. All authored callables pass the existing documentation safeguards.

| Gate | Result | Whole-command wall time |
|---|---|---:|
| Focused native window, command, and size cases | PASS; 11 cases | 0.01 s |
| Real tmux 3.4/3.7 creation, selection, redraw, and input | PASS; 4 cases | 0.64 s |
| Mid native, Python, Node, types, generation, formatting, and integration | PASS; 86 native cases | 4.99 s |
| Full GCC native and binding CTest suite | PASS; 91 tests | 4.02 s |
| Strict ASan/UBSan/LeakSanitizer suite and controlled negatives | PASS | 88.31 s |
| Bounded native, tmux, and terminal fuzz replay | PASS; 6,000 runs | 2.01 s |
| Doxygen/compiler/language documentation and controlled negatives | PASS | 154.05 s |
| clang-tidy and fatal negative probe | PASS | 115.67 s |
| Offline wheel, sdist, and npm consumer checks | PASS | 43.52 s |
| Standalone source, install, adapters, and native consumer | PASS | 66.82 s |

The full objective remains open. Interactive window-navigation bindings,
automatic naming, implicit and relative targets, window-selection events,
hooks, broader command grammar, copy mode, reconnect/recovery, complete binding
lifetimes, older profiles, and the remaining platform and architecture audit
still require implementation or verification. Installed package checks here
prove their configured build, loading, and type contracts; they do not prove
every installed runtime and daemon-discovery requirement.

## 2026-10-13: Ubuntu 26.04 toolchain

The current Ubuntu 26.04.1 host runs the locked LLVM 23.1.3 tools, CMake
4.4.4, Ninja 1.13.2, and Doxygen 1.18.0. Those were already current final
releases. The second compiler now uses verified Ubuntu GCC 15.2 packages;
its libstdc++ and libgcc runtime files match the host. Upstream GCC 16.2
remains unverified. [Toolchain support](toolchain.md) records release sources,
support boundaries, and upgrade rules.

Current CPython 3.15.0, uv 0.13.0, Ruff 0.17.0, ty 0.0.86, Node 26.11.1,
and Oxc/Vitest tooling are locked and provisioned. Python requires 3.13;
3.12 has passed the requested three-year window. Both locked Node runtimes
use stable Node-API 10. C++23 remains the baseline; the C++26 preset now
has build and test entries. CMake probes monadic expected operations,
borrowed spans, enum conversions, and move-only continuations. A copied
probe with a missing monadic operation fails through the compiler and the
required-facility diagnostic; the unmodified probe passes.

Bootstrap updates stale uv installations, selects the locked interpreter,
and confines interpreter links to its project-local tool directory. Its
regression test failed before both corrections and passes afterward.
The LLVM binaries require no legacy ICU package or library-path injection.
Bootstrap also obtains the exact hash-verified tmux 3.4 package so setup
does not depend on the host's newer tmux binary.

An instrumented admission test exposed a race between expected server
closure and a later startup write. Identification completion and startup
now share one write; closure and absence of effects remain asserted.
The full sanitizer suite passes with its existing negative probes and
external-library suppressions.

| Gate | Result | Whole-command wall time |
|---|---|---:|
| Configured mid loop | PASS | 5.14 s |
| GCC 15 native and both binding suites | PASS; 91 tests | 2.91 s |
| C++26 native and both binding suites | PASS; 91 tests | 2.79 s |
| Python 3.13 minimum, integration/compatibility/tooling | PASS; 73 cases | 1.55 s |
| Ubuntu Python 3.14, integration/compatibility/tooling | PASS; 73 cases | 1.79 s |
| ASan/UBSan/LeakSanitizer and controlled negatives | PASS | 10.42 s |
| Bounded native, tmux, and terminal fuzz replay | PASS; 6,000 runs | 2.60 s |
| Doxygen/compiler/language documentation and negatives | PASS | 8.88 s |
| clang-tidy and fatal negative probe | PASS | 140.25 s |
| Offline wheel/sdist/npm consumers | PASS | 44.36 s |
| Standalone source, install, adapters, and native consumer | PASS | 60.30 s |

The documentation result reuses an unchanged compiler inventory; the cold
run after the tool update took 209.07 seconds. Builds used fresh CMake ABI
metadata after the interpreter change. Source-wide application acceptance,
full tmux parity, installed daemon discovery, and the remaining objective
requirements stay open.

## 2026-10-13: Interactive window navigation

Prefix-`n` and prefix-`p` traverse the invoking session's window memberships
in index order and wrap. Prefix digits select their exact index. Missing
indices preserve selection and attachment without status feedback.
Entity-local typed bindings register at startup and invoke `SelectWindow`
through the immutable key catalog.

`ClientSelection` copies the current session, membership, window, and pane
identities for each invocation. Shared windows retain independent session
selections. `client_selection_changed` requests fresh routing before later
bytes from the same terminal read; it covers window and pane changes.

The real tmux 3.4 and 3.7 attachment tests first failed because navigation
input reached the old pane. They now prove sparse-index wrapping, digit
selection, same-read input redirection, sizing, and terminal restoration.
Native cases cover shared memberships, missing-index preservation, and the
required selection operation. Removing the foreign-session guard makes its
native ownership assertion fail; restoring it passes the focused cases.

| Gate | Result | Whole-command wall time |
|---|---|---:|
| Focused ownership negative and restored window-key cases | PASS; 9 cases | 2.02 s |
| Real tmux 3.4/3.7 window navigation | PASS; 2 cases | 0.22 s |
| Configured mid loop | PASS; 88 native cases | 7.40 s |
| GCC 15 native and both binding suites | PASS; 93 tests | 2.80 s |
| C++26 native and both binding suites | PASS; 93 tests | 3.24 s |
| ASan/UBSan/LeakSanitizer and controlled negatives | PASS | 45.03 s |
| Bounded native, tmux, and terminal fuzz replay | PASS; 6,000 runs | 2.36 s |
| Doxygen/compiler/language documentation and negatives | PASS | 181.42 s |
| clang-tidy and fatal negative probe | PASS | 130.12 s |
| Offline wheel/sdist/npm consumers | PASS | 38.66 s |
| Standalone source, install, adapters, and native consumer | PASS | 67.79 s |

Creation keys, automatic naming, command queues, configurable key tables,
status feedback, window-selection notifications, and the broader objective
remain open. The bounded byte queue alone does not establish a bounded
number of key operations per event-loop turn; that fairness boundary still
needs a focused test and continuation policy.

## 2026-10-13: Client input fairness

`ClientKeyInput` now shares a 64-decision allowance across all target changes
in one client servicing turn. Consumed prefix transitions, bindings, and
passthrough segments use that allowance. Exhaustion retains table state and
ordered bytes; `ClientTerminalRoute::key_routing_deferred` schedules another
daemon turn without requiring fresh terminal input. Rejected program input
waits for useful PTY progress instead of requesting that continuation.

Native tests first consumed all 200 commands in one call, including across
pane changes. They now prove partial progress and completion in later turns
without new input. Omitting the daemon continuation stalled both real tmux
3.4 and 3.7 clients before trailing text reached the pane. The restored
continuation passes that same batch test, attachment, and restoration.

| Gate | Result | Whole-command wall time |
|---|---|---:|
| Clang native and both binding CTest suites | PASS; 94 tests | 2.80 s |
| Configured mid loop | PASS; 89 native cases | 8.96 s |
| GCC 15 native and both binding CTest suites | PASS; 94 tests | 3.91 s |
| C++26 native and both binding CTest suites | PASS; 94 tests | 9.00 s |
| ASan/UBSan/LeakSanitizer and controlled negatives | PASS | 31.71 s |
| Bounded native, tmux, and terminal fuzz replay | PASS; 6,000 runs | 3.51 s |
| Doxygen/compiler/language documentation and negatives | PASS | 208.16 s |
| clang-tidy and fatal negative probe | PASS | 120.70 s |
| Offline wheel/sdist/npm consumers | PASS | 56.98 s |
| Standalone source, install, adapters, and native consumer | PASS | 87.23 s |

This bounds routing decisions, not an individual operation's duration.
Global fairness, command queues, broader interactive behavior, and the
remaining full objective stay open. Further commits remain local under the
current no-push instruction.

## 2026-10-13: Shared window names

`RenameWindow` owns native identity 31 and the `window_names` capability.
It resolves a live shared window, validates the replacement name, and
returns `WindowSnapshot`. Memberships and session selections remain intact;
an unchanged name preserves the revision. Creation and renaming share
nonempty UTF-8 names bounded to 128 bytes without ASCII controls or DEL.

Registered `rename-window`/`renamew` resolves an exact `session:index`
membership at execution, then invokes the shared operation. Python and Node
use the compiled connection adapter and generated declarations. Format
expressions, implicit targets, automatic names, hooks, rename notifications,
and interactive rename prompts remain unsupported in compatibility reports.

Native and real-client tests failed before registration; Python and Node
failed before their methods existed. The restored paths rename shared state
and preserve retained programs. Removing name validation fails the native
rejection assertion. Malformed native traffic and stock format expressions
fail before mutation. The installed C++ consumer also performs a rename.

| Gate | Result | Whole-command wall time |
|---|---|---:|
| Name-validation negative and restored native window/command cases | PASS; 11 cases | 2.48 s |
| Configured mid loop | PASS; 90 native cases | 5.17 s |
| GCC 15 native and both binding CTest suites | PASS; 95 tests | 2.81 s |
| C++26 native and both binding CTest suites | PASS; 95 tests | 4.19 s |
| ASan/UBSan/LeakSanitizer and controlled negatives | PASS | 69.53 s |
| Bounded native, tmux, and terminal fuzz replay | PASS; 6,000 runs | 2.94 s |
| Doxygen/compiler/language documentation and negatives | PASS | 171.28 s |
| clang-tidy and fatal negative probe | PASS | 131.66 s |
| Offline wheel/sdist/npm consumers | PASS | 95.00 s |
| Standalone source, install, adapters, and native rename consumer | PASS | 118.54 s |

The full objective remains incomplete. This slice is committed locally;
the no-push instruction remains in effect.

## 2026-10-13: Shared window navigation operations

`NextWindow` and `PreviousWindow` own native identities 32 and 33. Each
resolves the session's current membership at execution, traverses its
ordered indices with wrapping, and reuses `SelectWindow` for mutation and
sizing. Core lookup uses the indexed membership map; key adapters no longer
materialize and traverse a copied window list.

Stock `next-window`/`next` and `previous-window`/`prev` require an explicit
`-t session`. Prefix keys and the Python/Node methods invoke those same
operations. A shared selection-effect helper keeps the key adapters limited
to input routing. Alert filters, last-window history, implicit targets,
hooks, and window-selection notifications remain unsupported.

Stock and binding tests failed before the operations were exposed. They now
prove sparse wrapping, independent linked-session selection, stale-session
errors, typed copied results, and real tmux 3.4/3.7 aliases. Native catalog
cases independently omit each navigation operation and reject its binding
before publication. Existing key tests retain single-window revision and
same-read routing coverage. The installed native consumer exercises both
operations without borrowing implementation sources.

| Gate | Result | Whole-command wall time |
|---|---|---:|
| Configured mid loop | PASS; 90 native cases | 5.02 s |
| GCC 15 native and both binding CTest suites | PASS; 95 tests | 3.65 s |
| C++26 native and both binding CTest suites | PASS; 95 tests | 4.28 s |
| ASan/UBSan/LeakSanitizer and controlled negatives | PASS | 65.78 s |
| Bounded native, tmux, and terminal fuzz replay | PASS; 6,000 runs | 3.09 s |
| Doxygen/compiler/language documentation and negatives | PASS | 205.52 s |
| clang-tidy and fatal negative probe | PASS | 137.78 s |
| Offline wheel/sdist/npm consumers | PASS | 92.97 s |
| Standalone source, install, adapters, and native navigation consumer | PASS | 112.42 s |

These operations complete this navigation slice. Broader commands, copy
mode, configuration, notifications, protocol subsets, binding lifetimes,
platform verification, and the full objective remain open. This checkpoint
remains local under the no-push instruction.

## Pane border resizing verified locally

`ResizePane` moves the nearest matching border in a shared window without
changing its outer dimensions or active pane. It follows tmux's preceding
border rule for the final child, ordered sibling donors, and recursive
one-cell minima. An absent border, zero movement, or exhausted donors
preserves the window revision. Native operation `pane.resize` has identity
34; Python and Node expose `resize_pane` and `resizePane`.

Registered `resize-pane`/`resizep` accepts one direction, an exact pane
target, and an optional count in `1..2147483647`. Real tmux 3.4 and 3.7
fixtures reject zero counts; the native API retains zero as a no-op.
Compatibility reports state the supported grammar and remaining limits.

Splitting, client-driven window sizing, and manual resizing share terminal
validation and size recovery. A controlled missing-restoration case fails
on both the retained terminal width and the kernel's accepted PTY width.
Restoration makes those checks pass while preserving the layout revision.
Dimensions can be restored; terminal-state and program effects remain
observable. Fixed enum storage permits validating malformed representations
before wire narrowing; no analyzer warnings are disabled.

Native cases prove nested ancestry, donor ordering, minimum clamping,
linked-window ownership, preserved selection, and malformed-before-effects
behavior. Differential cases compare every pane against both owned stock
servers. A real pane program reports the resulting 22-by-78 terminal.
Ordinary-client cases also prove redraw after manual resizing. Every new
callable has a brief compiler- or language-AST-checked description.

| Gate | Result | Whole-command wall time |
|---|---|---:|
| Focused native layout, pane, and command cases | PASS | 0.01 s |
| Configured mid loop | PASS; 92 native cases | 5.72 s |
| GCC 15 native and both binding CTest suites | PASS; 97 tests | 3.65 s |
| C++26 native and both binding CTest suites | PASS; 97 tests | 3.54 s |
| ASan/UBSan/LeakSanitizer and controlled negatives | PASS | 66.52 s |
| Bounded native, tmux, and terminal fuzz replay | PASS; 6,000 runs | 2.57 s |
| Doxygen/compiler/language documentation and negatives | PASS | 240.57 s |
| clang-tidy and fatal negative probe | PASS | 148.08 s |
| Offline wheel/sdist/npm import and type consumers | PASS | 56.78 s |
| Fresh source build/install and native resize consumer | PASS | 65.98 s |

Absolute sizes, zoom, mouse resizing, resize keys, and layout notifications
remain open. Copy mode, broader command/configuration support, protocol
subsets, binding lifetimes, installed binding behavior, platform evidence,
and the full objective also remain unfinished. This checkpoint stays local.

## Installed bindings verified against the packaged daemon

Earlier package checks inherited build-tree loader overrides. Python could
therefore import the development extension while an installed wheel was
present. Those import/type results did not establish installed runtime
behavior. Consumer processes now remove loader overrides; Python also uses
isolated mode. Both adapters must resolve beneath their fresh installation.

The wheel is rebuilt from the source distribution. Its executable daemon
signals readiness through an owned pipe. Installed Python creates and renames
a persistent shell session; the same installed npm addon under Node Current
and LTS observes its server identity, renames it, exchanges actual PTY bytes,
and checks missing-entity and closed-connection errors. Python reconnects and
verifies both runtimes' distinct output and retained session identity.

A negative check first proves that a working development addon can conceal
a missing installed addon, then requires rejection with loader overrides
removed. Deliberately disabling that isolation failed the gate. The original
Python import also failed the new provenance assertion. Cleanup owns the
daemon PID and has bounded graceful shutdown and forced reaping. Runtime
success is reported after cleanup; the package transcript is retained.

| Gate | Result | Whole-command wall time |
|---|---|---:|
| Configured mid loop | PASS | 5.44 s |
| Documentation inventories and controlled negatives | PASS | 9.68 s |
| Offline installed Python and Node Current/LTS runtime consumers | PASS | 32.96 s |

An independent review found no blocking issue. Automatic daemon discovery,
the full Python interpreter matrix, broader lifetimes, and the remaining
objective still require work. This checkpoint remains local; nothing is
pushed.

## Seven named layouts with independent logical pane order

`Window::pane_order` now owns tmux's logical pane list independently of
geometric tree traversal. Splitting prepares insertion after the target
before program effects and commits it with the candidate layout. Pane
listing and next-pane selection consume that order. Mirrored layouts can
therefore move the main pane while retaining identities and selection.

Registered `SelectLayout` has native identity 35, `window.select_layout`.
Its enum and immutable name catalog declare seven presets; the stock
`select-layout`/`selectl` adapter and Node resolve exact names through that
catalog. Python exposes `WindowLayoutPreset`. Generated C++ assertions check
Node's declared names against the catalog; a deliberate spelling change
now fails compilation. No new transport dispatch branch is required.

Preset builders retain tmux's border, main-size, tiled-grid, and residual
rules. They validate membership and bounded dimensions before changing
the candidate tree or resizing PTYs. A structural comparison makes an
identical tree a no-op; reselecting after manual resizing restores the
arrangement. Shared window links and active pane identity remain intact.

The real comparison exposed a release difference: tmux 3.4 assigns all
residual cells to the final child of even layouts and secondary main
strips; 3.7 distributes them from the first child. C++ follows the modern
rules consistently across clients. Both stock versions select all seven
presets and match an owned 3.7 reference exactly. Separate 3.4 reference
cases characterize all five older presets and reject mirrored names.
The compatibility report declares the rounding limit; tiled retains the
same final-pane/final-row rule in both releases. No tolerance hides it.

Focused native and both binding tests failed before implementation. They
now cover mirrors, logical insertion, linked ownership, reapplication,
residual cells, minimum expansion, capacity rejection, malformed traffic
before effects, and persistent program traffic. Installed Python and one
npm addon under Node Current/LTS rearrange the same packaged daemon's
three panes and verify copied geometry, selection, and real shell output.
The installed C++ consumer also exercises a mirrored layout.

| Gate | Result | Whole-command wall time |
|---|---|---:|
| Focused native layout, ownership, and catalog cases | PASS; 10 cases | 0.01 s |
| Configured mid loop | PASS; 100 native cases | 6.60 s |
| GCC 15 native and both binding CTest suites | PASS; 105 tests | 4.77 s |
| C++26 native and both binding CTest suites | PASS; 105 tests | 4.29 s |
| ASan/UBSan/LeakSanitizer and controlled negatives | PASS | 52.92 s |
| Bounded native, tmux, and terminal fuzz replay | PASS; 6,000 runs | 2.07 s |
| Doxygen/compiler/language documentation and negatives | PASS | 237.00 s |
| clang-tidy and fatal negative probe | PASS | 142.62 s |
| Offline installed Python and Node Current/LTS runtime consumers | PASS | 49.13 s |
| Fresh source build/install and native layout consumer | PASS | 56.62 s |

One GCC protocol run reached its five-second deadline during concurrent
compilation and analysis. An isolated exact-environment diagnostic passed
52 protocol cases in 2.30 seconds; subsequent full compiler suites ran
without competing builds and passed. No deadline or assertion was weakened.
Independent review found no blocking issue; the compatibility wording was
qualified to exclude tiled allocation from the older rounding difference.

Configurable layout sizes, cycling, previous/custom layouts, border options,
hooks, notifications, absolute pane sizes, copy mode, daemon discovery,
broader protocol and binding contracts, platform evidence, and the full
objective remain open. This checkpoint remains local; nothing is pushed.

## History captures, pane display, and automatic paste buffers

Terminal history captures now own chronological rows at their original
widths and preserve continuation boundaries through scrolling and resize.
Alternate-screen capture excludes hidden primary history. Hash-checked
external call sites preserve metadata before libvterm moves it; bounded
C++ callbacks own that metadata and cannot throw across the C boundary.
The terminal fuzzer compares fragmented and whole history captures.

Client composition consumes `PaneScreenSnapshot`, leaving parser/history
facts separate from the pane's chosen display. Automatic buffers have
their own 50-entry bound, collision-free names, and oldest-entry eviction.
Named buffers retain their separate bound. Registered native operations,
Python, Node, stock commands, and prefix-`]` share creation, enumeration,
and default paste behavior. Default paste skips named entries. tmux 3.7's
unsafe-byte escaping remains an explicit fidelity limit.

Input-producing bindings yield before processing their retained suffix so
routing resolves capacity again. Permanently closed program input drops
unbound spans while preserving later controls; temporary backpressure
retains them. Both paths preserve the shared 64-decision allowance.
Focused tests failed before these fixes and pass with real PTY EOF.

| Gate | Result | Whole-command wall time |
|---|---|---:|
| Configured mid loop | PASS; 114 native cases | 7.12 s |
| Clang build and complete CTest suites | PASS; 120 tests | 5.39 s |
| GCC 15 build and complete CTest suites | PASS; 120 tests | 5.29 s |
| C++26 build and complete CTest suites | PASS; 120 tests | 5.26 s |
| ASan/UBSan/LeakSanitizer and controlled negatives | PASS | 15.60 s |
| Bounded native, tmux, and terminal fuzz replay | PASS; 6,000 runs | 3.15 s |
| Documentation inventories and controlled negatives | PASS | 203.03 s |
| clang-tidy and fatal negative probe | PASS | 145.11 s |
| Installed Python and Node Current/LTS shared-daemon consumers | PASS | 62.13 s |
| Fresh standalone build/install and native consumer | PASS | 62.76 s |

The combined protocol gate exceeded five seconds under instrumentation.
Separate native-reply and stock-client gates retain every case and the
original deadlines. Deliberate assertions proved each gate rejects failure.
Short basetemps keep reference sockets within the UNIX path bound; the
longer initial stock basetemp failed with an overlong socket name.
Independent reviews found no blocking issue in these foundations.

Basic copy mode remains open. Its backing grid, cursor, selection, reflow,
persistent key tables, and incremental terminal-key decoding are planned
in `implementation.md`. An inherited limitation also remains: a binding
that sends program input after EOF can close the client transport instead
of reporting its operation error while preserving attachment. Broader
commands, configuration, protocol coverage, lifetimes, discovery, platform
evidence, and the complete objective remain unfinished. No changes were
pushed.

## Window mode keys and scoped option commands

`Window` now owns typed `mode-keys` overrides and inherits live global
window defaults. Existing windows follow changed defaults; assigning an
inherited value pins it locally. Linked sessions share the same setting.
Global assignments prepare changed values and affected windows before
mutation. Effective snapshots retain server ownership and window freshness.

Entity-local assignment and read operations serve C++, Python, and Node.
The shared `set-option` command selects session or window assignments from
their option catalogs. `set-window-option` aliases force window scope.
Grouped flags and explicit targets are declared; unsupported forms fail
before effects. Real tmux 3.4 and 3.7 references verify the supported subset.

| Gate | Result | Whole-command wall time |
|---|---|---:|
| Configured mid loop | PASS; 122 native cases | 9.11 s |
| Clang build and complete CTest suites | PASS; 133 tests | 12.58 s |
| GCC 15 build and complete CTest suites | PASS; 133 tests | 114.61 s |
| C++26 build and complete CTest suites | PASS; 133 tests | 73.10 s |
| ASan/UBSan/LeakSanitizer and controlled negatives | PASS | 21.59 s |
| Bounded native, tmux, and terminal fuzz replay | PASS | 3.22 s |
| Documentation inventories and controlled negatives | PASS; 1,163 C++ callables | 94.42 s |
| clang-tidy and fatal negative probe | PASS | 233.16 s |
| Installed Python and Node Current/LTS consumers | PASS | 65.67 s |
| Fresh standalone build/install and native consumer | PASS | 80.48 s |

Stock command and layout checks now have separate gates. Every original
test body and five-second bound remains; controlled failures prove all new
gates reject defects. Layout reference matrices are tagged for the outer
loop. The installed fixture clears editor defaults only for its owned
daemon; package checks also pass with host editor variables selecting vi.

Sequential compiler inventory exceeded the documentation budget. Four
isolated workers preserve deterministic ordering and complete coverage;
comparison with the original checker matched every translation unit.
Timeout cleanup terminates the owned verification process group. A
controlled descendant test failed with the old helper and passed with the
new helper. Malformed enum tests use explicit byte representations without
suppressing analyzer diagnostics or removing invalid-value assertions.

Basic copy mode, key decoding, reflow, broader commands and configuration,
protocol coverage, lifetimes, discovery, platform evidence, benchmarks,
and the complete objective remain open. This checkpoint is local; no
changes were pushed.

## Basic copy mode and decoded terminal keys

`Pane` owns frozen copy backing, cursor, viewport, and character selection.
Program parsing, output retention, terminal replies, and reaping continue
behind it. Re-entry and detach preserve the mode; cancellation restores the
current program display. Resize prepares every copy reflow before PTY
changes and commits it after successful geometry mutation. Retained copy
state remains usable after program EOF.

Nine entity-local operations serve C++, synchronous Python calls with GIL
release, and Node promises. Snapshots carry server ownership and display
freshness. A typed immutable catalog declares 20 stock actions and derives
its native dependencies. Startup registration remains separate from frozen
lookup. Real tmux 3.4 and 3.7 clients share selection and navigation, retain
frozen displays through hidden output, resize, copy, paste into a real
program, and detach without destroying their session.

The bounded terminal decoder retains original byte spans and one initial
fragment deadline. Prefix handling precedes the live pane key table; mode
changes resolve the retained input suffix again. Permanent matched-action
errors consume their key, preserve attachment, and produce bounded client
feedback. `copy_keys_store_server_buffer` names the interactive adaptation
from default copy-pipe keys to automatic server buffers.

Python, shared-server, and session-event checks have separate five-second
gates. The real 4,097-RPC retention case is tagged for the outer loop.
Original test ASTs remain unchanged except that marker. Controlled defects
prove the new gates and recovery assertion fail. Node defaults now accept
explicit `undefined`, while zero counts preserve state and invalid values
remain rejected. The installed shell fixture emits LF and verifies exact
PTY-translated CRLF bytes.

| Gate | Result | Whole-command wall time |
|---|---|---:|
| Configured mid loop | PASS; 143 native cases and all fast binding gates | 7.47 s |
| Clang, GCC 15, and C++26 configure/build/CTest matrix | PASS; 159 tests per preset | 123.03 s |
| ASan/UBSan/LeakSanitizer and controlled negatives | PASS; 159 tests | 54.99 s |
| Bounded native, tmux, and terminal fuzz replay | PASS | 3.84 s |
| Documentation inventories and controlled negatives | PASS; 1,355 C++ callables | 97.06 s |
| clang-tidy and fatal negative probe | PASS | 184.55 s |
| Installed Python and Node Current/LTS consumers | PASS | 55.77 s |
| Fresh standalone build/install and native consumer | PASS | 87.58 s |

Selection and reflow preserve written-space extent and whole Unicode cells.
Historical erased-cell high-water marks, original tab provenance, search,
word/rectangle selection, mouse input, clipboard/pipelines, custom mode
styles, and configurable key decoding remain unsupported. Broader commands,
configuration, layouts, protocol coverage, async lifetimes, recovery,
discovery, platform evidence, benchmarks, and the complete objective remain
open. This checkpoint is local; no changes were pushed.

## Stock session lifecycle and target identity

Stock `has-session`/`has` and `kill-session` use entity-local typed adapters.
Their descriptions declare the session lookup and deletion dependencies;
startup rejects missing operations. Queries return empty successful output
without changing session metadata. Deletion preserves shared windows and
programs still linked into another session. Implicit targets, extra operands,
groups, and unsupported deletion flags are rejected before effects.

Dollar-prefixed targets now resolve only decimal identities, including
leading zeros. The previous resolver could select a session whose literal
name shadowed another identity. Independent native regressions fail with
the original resolver. Both pinned stock references confirm the namespace
rule and the new command behavior.

Real tmux 3.4 and 3.7 clients verify linked-program traffic, ordinary-client
exit and complete terminal restoration. Control self-deletion retains the
named channel adaptation, with matching result guards before catalog
notifications, further commands, and explicit shutdown. The quirk and
window-key feedback descriptions now reflect implemented behavior.
Restoration failure can report detachment effects already performed.

| Gate | Result | Whole-command wall time |
|---|---|---:|
| Configured mid loop | PASS; 147 native cases and fast binding checks | 7.11 s |
| Clang, GCC 15, and C++26 configure/build/CTest matrix | PASS; 165 tests per preset | 25.41 s |
| ASan/UBSan/LeakSanitizer and controlled negatives | PASS; 165 tests | 20.72 s |
| Bounded native, tmux, and terminal fuzz replay | PASS | 3.01 s |
| Documentation inventories and controlled negatives | PASS; 1,363 C++ callables | 110.35 s |
| clang-tidy and fatal negative probe | PASS | 172.91 s |
| Installed Python and Node Current/LTS consumers | PASS | 44.30 s |
| Fresh standalone build/install and native consumer | PASS | 66.34 s |

The reference matrix is tagged for the outer loop; attachment and control
checks have a separate fast gate. Both retain five-second bounds.
Controlled defects prove both gates fail. Reversing the guard/notification
ordering assertion fails both real-client cases; restoring it passes.

Layout cycling, absolute sizing, zoom, read commands and richer formats,
command queues, configuration, hooks, complete asynchronous products,
recovery, discovery, platform evidence, and benchmarks remain required.
The full objective remains open. No changes were pushed.

## Window-owned layout cycling checkpoint (2026-10-14)

`Window::last_layout_preset` retains successful named intent independently
of pane geometry. `NextLayout` and `PreviousLayout` reuse named selection
and prepared resizing. An unselected window cycles forward to even-horizontal
or backward to tiled; the seven modern presets wrap in both directions.
Manual resizing and additional session memberships preserve that intent.
Changed intent advances window metadata even on a singleton, while unchanged
geometry preserves PTY dimensions, terminal revision, and frozen copy state.
The same preset and partition preserves the window revision. Failed resize
preparation preserves geometry, intent, revisions, and copy selection.

Typed native operations, Python methods, and Node promises share these
contracts. Stock commands and aliases, select-layout -n/-p, and prefix-Space
reach the same window operations. Layout effects re-resolve retained terminal
input within the existing 64-decision allowance. Rejected syntax has no
layout effects. Real tmux 3.4 and 3.7 clients match the 3.7 reference cycle;
a separate 3.4 reference verifies its older five-preset ordering difference.

Behavior, missing-binding, and unsupported-command RED witnesses were
recorded before implementation. Native tests cover incomplete catalog
rejection, linked ownership, singleton freshness, real later-PTY failure,
backpressure, and coalesced terminal suffixes. Installed Python and Node
Current/LTS consumers exercise both operations on shared server state.

| Gate | Result | Whole-command wall time |
|---|---|---:|
| Configured mid loop | PASS; 155 native cases and fast binding checks | 7.38 s |
| Clang, GCC 15, and C++26 build/CTest matrix | PASS; 175 tests per preset | 32.23 s |
| ASan/UBSan/LeakSanitizer and controlled negatives | PASS | 82.52 s |
| Bounded native, tmux, and terminal fuzz replay | PASS | 3.11 s |
| Documentation inventories and controlled negatives | PASS; 1,395 C++ callables | 77.44 s |
| clang-tidy and fatal negative probe | PASS | 179.31 s |
| Installed Python and Node Current/LTS consumers | PASS | 58.17 s |
| Fresh standalone build/install and native consumer | PASS | 66.63 s |

Absolute sizing, zoom, read commands and richer formats, command queues,
configuration, hooks, complete asynchronous products, recovery, discovery,
platform evidence, benchmarks, and the full architectural sweep remain
required. The next absolute-sizing skeleton is recorded in the implementation
plan. The full objective remains open. No changes were pushed.

## Absolute pane sizing checkpoint (2026-10-14)

`ResizePaneTo` requests optional columns and rows and returns accepted pane
geometry. At least one positive dimension within INT_MAX is required.
`WindowLayout` validates the complete request before changing a candidate,
then applies columns before rows through the closest matching ancestors.
The final child reverses border movement. Relative and absolute resizing
share ordered donor transfer and recursive minima. Both axes commit once
through existing PTY/copy preparation; unchanged geometry preserves revisions
and frozen selection. Window size, active pane, links, and named preset
intent survive. Failed preparation preserves committed layout and copy state;
already delivered program signals cannot be retracted.

Native API identity 52, Python resize_pane_to, and Node resizePaneTo share
the operation. Nullable dimensions preserve omitted axes. Stock resize-pane
and resizep accept -x/-y with exact pane targets, and declare both relative
and absolute operation dependencies. The positive subset rejects zero,
percentages, duplicate or mixed flags, and invalid second dimensions before
effects. Owned tmux 3.4 and 3.7 references match nested geometry, clamping,
selection, and accepted C++ program dimensions.

Tests were written before production changes. Missing native API, missing
language methods, and rejected real stock commands supplied RED evidence.
Five native cases cover ancestor/sign rules, whole-request rejection,
shared two-axis commit, later PTY failure, and closed wire presence masks.
Three command cases cover dependencies, typed parsing, and rejected effects.
Both installed language products exercise an inactive shared pane.

| Gate | Result | Whole-command wall time |
|---|---|---:|
| Configured mid loop | PASS; 163 native cases and fast binding checks | 8.53 s |
| Clang, GCC 15, and C++26 build/CTest matrix | PASS; 184 tests per preset | 148.31 s |
| ASan/UBSan/LeakSanitizer and controlled negatives | PASS | 84.52 s |
| Bounded native, tmux, and terminal fuzz replay | PASS | 3.21 s |
| Documentation inventories and controlled negatives | PASS; 1,418 C++ callables | 83.36 s |
| clang-tidy and fatal negative probe | PASS | 198.67 s |
| Installed Python and Node Current/LTS consumers | PASS | 66.02 s |
| Fresh standalone build/install and native consumer | PASS | 73.67 s |

The zoom study identifies window-owned saved partitions, complete hidden
membership cleanup, and saved-tree size arbitration as prerequisites;
renderer-only changes would violate ownership. Its planned operations and
compatibility contingencies are recorded in the implementation plan.
Zoom, richer read commands and formats, command queues, configuration,
hooks, complete asynchronous products, recovery, discovery, platform evidence,
benchmarks, and the full architectural sweep remain required. The complete
objective remains open. No changes were pushed.


## 2026-10-14: Window-owned zoom and restored tooling

Starting state: `cpp` at `bc59f8d26`; tracked and untracked source changes
were empty. The user authorized continuation and prohibited pushing.
After the local environment and build tree were removed, explicit locked
bootstrap restored Python 3.15.0, the uv workspace, native tools, and stock
fixtures. The unmodified 3.4 package was restored; the pinned 3.7 source
fixture was rebuilt. The rebuilt host tmux reports 3.6.

`Window` now retains a saved complete partition independently of its visible
zoom projection. Logical pane order and linked memberships survive zoom;
hidden programs remain serviceable and final-link removal retires them.
`TogglePaneZoom` (53) and `ReadWindowZoom` (54) return the owner-qualified
`WindowZoomSnapshot` with an optional pane. Singleton toggles preserve the
revision. Leaving zoom retains selection even when another pane is named.

Typed selection and split flags preserve existing zoom or zoom the new pane.
True flags require negotiated `pane_zoom` before an operation connection is
opened; default requests retain their prior payloads and exact operation
metadata. This preserves request shapes, not a general compatibility promise
for older native SDKs. Python and Node expose the same C++ operations,
readonly declarations, exact identities, and strict positive/negative types.

Stock adapters register `resize-pane -Z`, `select-pane -Z`, `split-window -Z`,
and prefix-z through the same operations. Closed resize forms reject mixed
flags before effects. `layout_requests_validate_before_effects` declares
state preservation on rejected requests; `zoom_resize_commits_final_geometry`
declares the omitted intermediate terminal reflows and resize signals.
Matching final rectangles does not establish complete terminal fidelity.

Review corrected exception classification in the new snapshot decoders and
added scoped cleanup for partial pane/program registration. Split spawning
attempts prior-size restoration before propagating an exception. Real
forkpty failure and later successful admission are tested; allocation
exceptions were source-reviewed without adding an intrusive fault hook.
Size restoration cannot retract delivered signals or guarantee recovery if
restoration itself fails. Native optional-capability, malformed-reply,
linked-window, hidden-pane, copy-state, and key-backpressure cases passed.

The documentation gate detected missing declarations, a multi-sentence
brief, and a duplicated stock-command contract. Those were corrected;
absolute-resize and zoom fixtures now share the bounded stock helper.
Interactive zoom checks inspect the redraw containing post-zoom input,
allowing an earlier queued redraw to precede it. An older rejection fixture
now uses unsupported split printing rather than the newly supported -Z.

Final verification uses the reviewed authored/generated source fingerprints
in `_build/zoom-verified-source.json`. Every configured native/binding suite
contains 199 nonempty CTest cases, including 176 native cases. All three
presets and the instrumented suite passed.

| Check | Result | Whole-command wall time | Evidence |
|---|---|---:|---|
| Mid: native, Python, Node, types, formatting, generation, integration | PASS | 8.68 s | `_build/zoom-mid.log` |
| Clang C++23, GCC 15 C++23, optional Clang C++26 builds and full suites | PASS | 104.30 s | `_build/zoom-final-presets.log`, matching final build/test logs |
| ASan, UBSan, leak probes and both bindings | PASS | 55.47 s | `_build/zoom-sanitizers.log`, `_build/reports/sanitizer-*` |
| Three instrumented fuzz targets and retained seeds | PASS | 3.51 s | `_build/zoom-fuzzing.log`, `_build/reports/fuzz-*` |
| Strict Doxygen, 1,464 C++ callables, language contracts, controlled probes | PASS | 9.85 s | `_build/zoom-documentation.log`, callable and compiler inventories |
| Static analysis and fatal-diagnostic probe | PASS | 236.71 s | `_build/zoom-analysis.log`, analysis reports |
| Installed wheel, sdist, npm and native consumers | PASS | 73.14 s | `_build/zoom-packages.log`, package reports |
| Independent configure, build, install and consumers | PASS | 71.15 s | `_build/zoom-standalone.log`, standalone reports |
| Rebuilt host tmux 3.6, two focused zoom cases | PASS | 0.40 s | `_build/zoom-host-tmux.log` |
| Development no-op build | PASS | 0.12 s | `_build/zoom-noop.log` |

The first combined fresh GCC/C++26 batch reached its 300-second limit during
C++26 tests after both builds; that attempt is FAIL in
`_build/zoom-alternate-presets.log`. GCC passed all 199 cases in that run;
C++26 subsequently passed all 199 in its separate 10.83-second command.
The final complete three-preset command passed within its existing budget.
Earlier missing-API/feature RED observations preceded removal of their build
logs; those files were not reconstructed or presented as retained evidence.

Changes remain inside `cxx/`. The remote branch remained at `96b936d30`;
no push, tag, or publication was performed. Atomic local commits separate
shared fixtures, spawning cleanup, the native model/bindings, stock controls,
and documentation. Source checks and owned-process cleanup precede handoff.

The complete goal remains active. Full tmux parity, ordinary Python asyncio
operations, richer command/configuration/format/hook behavior, additional
terminal and copy fidelity, broader recovery/observation, platform evidence,
MCP discovery and benchmarks remain open. The next binding task is the
planned typed `AsyncServerConnection` and bounded native request scope;
synchronous GIL release alone does not satisfy that contract.

## 2026-10-14: Typed Python requests and native scopes

Starting state: clean `cpp` at `a156c9ab6`. Continuation remains authorized;
pushing remains prohibited. The restored locked environment and stock
fixtures remain in use.

`NativeRequestScope` owns one submission's cancellation, admission-time
deadline, and conservative effects. Request-local connection views share
negotiation and server identity. All 53 native adapters changed only their
invocation receiver, apart from formatting; encoded arguments and result
decoders remain shared. Transport cancellation interrupts one socket,
complete mutation frames retain possible effects, and accepted peer success
does not establish PTY delivery. Version-one native errors are unchanged.

`AsyncServerConnection` generates 53 typed coroutines and one session
subscription factory from compiled signatures. Separate ordinary and
observation pools preserve mutation progress; admission stays occupied
through loop delivery. Native deadlines include queue time. Python retains
typed results, context variables, cancellation arguments and counts, and
draining closure. Legacy subscription convenience uses the same scheduler.
Direct task awaits retain `RequestCancelledError` context; asyncio
aggregators may normalize cancelled tasks to plain `CancelledError`.

Review found and corrected three lifetime/deadline defects: loop-wide
cancellation could cancel retirement barriers before native completion;
overlapping native stream reads could block on cursor ownership; and
millisecond truncation rejected positive submillisecond deadlines. Protected
retirement/join, immediate overlap backpressure, and precise socket polling
address them. Canonical brief boundaries, generated wrapping, explicit Ruff
configuration, and error-field replacement keep documentation and types
deterministic without suppressing diagnostics.

Missing-API RED logs precede the implementation. Both native regressions
failed for their intended causes in `_build/async-readiness-stream-red.log`.
A deliberate removal of cleanup protection failed the subprocess teardown
witness in `_build/async-drain-negative.log`; protection was restored.
A deliberately wrong wait classification fails the compiled response-type
assertion in `_build/async-wait-contract-negative.log`. Real complete-frame
peers and a proxy prove sibling progress, queued cancellation, and one
actually committed mutation with a withheld reply and no retry.

The configured suites contain 207 nonempty CTest entries, including 182
native cases. Installed Python consumers await mutations, PTY traffic,
session events, errors, and closure against the wheel's C++ daemon while
preserving shared state for Node Current/LTS consumers.

| Check | Result | Whole-command wall time | Evidence |
|---|---|---:|---|
| Focused native scopes, socket readiness, old/new Python async suites | PASS | 4.37 s | `_build/async-focused-green.log` |
| Mid: native, both languages, types, formatting, generation, integration | PASS | 9.84 s | `_build/async-mid-pass.log` |
| Final mid recheck under host contention | PASS default budget; misses stretch | 14.89 s | `_build/async-final-mid.log` |
| Clang C++23, GCC C++23, optional Clang C++26 builds and full suites | PASS | 113.34 s | `_build/async-final-presets-command.log`, matching matrix logs |
| Sanitizers, strict docs and three fuzz targets, run sequentially | PASS | 154.18 s | `_build/async-sanitizers-docs-fuzz-command.log`, individual reports |
| Static analysis and fatal-diagnostic probe | PASS | 255.57 s | `_build/async-analysis.log` |
| Installed sdist/wheel, npm artifacts, typed consumers and shared daemon | PASS | 148.7 s including command setup within the combined batch | `_build/async-packages.log`, package reports |
| Combined package/standalone orchestration | FAIL | 300.24 s | `_build/async-packages-standalone-command.log` |
| Cold standalone build, four workers | FAIL | 300.71 s | `_build/async-standalone-final.log` |
| Cold standalone build, eight workers | FAIL | 300.38 s | `_build/async-standalone-parallel.log` |
| Retained fresh-source build continuation, install, both bindings and native consumer | PASS correctness; cold timing remains FAIL | 123.24 s additional work | `_build/async-standalone-recovery-command.log`, build/install reports |

The documentation gate covers 1,495 C++ callables and 608 Python contracts,
plus Node contracts and controlled negatives. The package/standalone batch
passed packages before its shared budget expired; standalone then exceeded
its own unchanged budget. Retained Ninja logs show saturated compile slots
and slow existing server units without the new scope dependency. Later
host samples show severe CPU contention; utilization during the complete
failed runs was not recorded. More workers did not resolve the gate, so
that speculative tooling change was reverted. Older standalone PASS
reports are stale and do not certify this checkpoint's cold-build timing.

The retained independent source build completed, installed its products,
loaded both bindings, and ran its external C++ consumer. First-party
translation units came from the copied source, with no original checkout
fallback. That continuation does not convert either cold run to PASS.
The existing budget remains unchanged.

The full goal remains active. The next binding slice is bounded Node
request cancellation and draining environment cleanup, documented in the
implementation plan. The cold standalone timing gate remains open, as do
full tmux parity, richer commands/configuration/formats/hooks, observation
and recovery, terminal fidelity, platform evidence, MCP, benchmarks, and
the complete architectural sweep. Changes remain inside `cxx/`; nothing
was pushed, tagged, or published.

## 2026-10-14: Bounded Node requests and environment cleanup

The checkpoint started at clean `63bba9555`. Local commit `273e70103`
adds bounded Node request ownership; `d653b85de` verifies its installed
consumers. The complete twenty-part objective remains active.

All 53 typed operations and session subscription creation accept final
request options. Generated operation contracts compile-check positional
arity, result types, and waiting classification. Separate C++ ordinary and
observation lanes retain admission through JavaScript delivery. Each
request owns its native cancellation and admission-time deadline;
transport code contains no operation-specific dispatch branches.

Main-thread delivery owns receiver references, async context, and promise
resolvers. Native workers retain only C++ state. `closeAsync()` and
asynchronous disposal cancel owned work and drain workers and delivery
through a precreated Node-API control work item. Each stream read owns a
fresh scope. Closing a connection preserves persistent server entities.
Cancellation exposes conservative effects without rollback or retry.

Review and failing cases exposed queued cancellation waiting behind an
active predecessor, queued stream disposal retaining that wait, and
temporary connection wrappers being collected before delivery. Queue
removal, stream-owned scopes, and receiver retention address these cases.
The twelve focused cases also exercise saturation, async context,
complete-frame cancellation, deadlines before transmission, and a real
committed mutation whose reply is withheld.

Sanitizers exposed leaked cached promise references and an opaque
Node-API deferred during forced worker termination. `NodePromise` now
retains `Promise.withResolvers()` values through explicitly released
references; teardown needs no JavaScript settlement. Listener disposal
cannot skip native cleanup, and every resolver status is checked.
Independent no-addon probes found a separate Node LTS eval leak; running
owned script files passes without adding a suppression.

Retained negative evidence includes `_build/node-requests-red.log`,
`_build/node-queued-cancel-red.log`,
`_build/node-queued-stream-red.log`, and
`_build/node-temporary-gc-red.log`. A deliberate omission of native
cleanup cancellation fails the worker-termination witness in
`_build/node-cleanup-negative.log`; restored source passes in
`_build/node-cleanup-restored-green.log`. The witness requires socket
retirement before its child host may exit, with one libuv worker.
`_build/node-reference-sanitize-focused.log` records the deferred leak;
`_build/node-promise-sanitize-focused.log` records the corrected result.

The configured suites retain 207 CTest entries, including 182 native
cases. Both Node runtimes exercise the compiled addon and installed
tarball against the C++ daemon. Python wheel/sdist and external C++
consumers remain required products and pass the configured package gates.

| Check | Result | Whole-command wall time | Evidence |
|---|---|---:|---|
| Instrumented shared server and Node Current/LTS lifetimes | PASS | 4.05 s | `_build/node-promise-sanitize-focused.log` |
| Mid: native, both languages, types, formatting, generation, integration | PASS | 9.94 s | `_build/node-request-final-mid.log` |
| Clang C++23, GCC C++23, Clang C++26 builds and full suites | PASS | 49.18 s | `_build/node-request-final-presets.log` |
| Full sanitizers and controlled fatal probes | PASS | 31.74 s | `_build/node-request-final-sanitizers.log` |
| Strict documentation and controlled coverage/bloat negatives | PASS | 95.17 s | `_build/node-request-final-documentation.log` |
| Full native analysis and controlled analyzer negative | PASS | 239.84 s | `_build/node-request-final-analysis.log` |
| Installed wheel, sdist, Node tarball, shared daemon, and C++ consumer | PASS | 61.56 s | `_build/node-request-final-packages.log` |
| Fresh standalone source build, install, both bindings, external C++ consumer | PASS | 86.22 s | `_build/node-request-final-standalone.log` |
| Three instrumented fuzz targets, 6000 runs | PASS | 3.59 s | `_build/node-request-final-fuzzing.log` |
| Development rebuild without changed inputs | PASS; no work | 0.11 s | `_build/node-request-final-noop.log` |

The cold standalone gate passes with the unchanged four workers and
300-second budget. Earlier timeout evidence remains historical; its
cause is unproven. Documentation, analysis, packages, and standalone fit
the default outer budget but miss its stretch target. System tmux reports
3.6; isolated stock 3.4 and 3.7 fixtures remain the tested compatibility
references and pass their declared subsets.

Independent review checked native ownership and cleanup, typed exposure,
default arguments, error fidelity, and installed consumers. This proves
the Node request slice, not full tmux parity. Stock read commands and
typed formats remain ahead of command queues, configuration, and hooks;
reconnection, broader observations, terminal fidelity, platform evidence,
MCP, benchmarks, and the complete architectural sweep remain required.
The check runner's timeout-output persistence needs a separate follow-up
so an interrupted gate cannot leave an older report in place.
All changes stay inside `cxx/`. Nothing was pushed, tagged, or published.


## 2026-10-14: Typed observations and stock read formats

`05805b600` adds the native observations and typed products;
`c91bd7787` registers stock readers and immutable format catalogs.

Native operations 55–57 add `ReadWindowLayout`, `ReadPaneStatus`, and
`ReadSessionWindowSelection`. Both bindings expose all three snapshots;
Python sync/async and Node promise interfaces now have 56 typed operation
methods. Existing snapshot payloads and the native v1 error envelope stay
unchanged. Installed consumers exercise these queries against shared state.

Window layouts serialize the complete saved partition and currently visible
partition with tmux checksums. Native decoding validates bounded cell grammar
and complete consumption as well as ownership, identity, and revision.
Pane status measures live libvterm allocation requests and retained history
cell capacity through its public allocator interface. PTY closure and
collected child status are separate prerequisites for `dead`; terminal
freshness advances when the final prerequisite arrives. Session-owned
selection history restores a surviving previous membership on closure and
remains independent across sessions linking the same shared window.

Registered `list-windows`/`lsw`, `list-panes`/`lsp`, and printed
`display-message`/`display` use typed query dependencies, captured target
context, immutable entity field catalogs, and compiled format grammar.
`list-sessions` shares that context. The obsolete snapshot-only formatter
was removed; session counts come from actual memberships and clients.
Rows preserve membership context and logical pane order through zoom.
Substituted names remain literal. Unknown fields expand empty; malformed
formats and unsupported jobs reject before effects, including empty listings.

The compatibility report declares two named adaptations:
`pane_history_bytes_use_terminal_storage` describes the measured native
storage metric, and `format_line_uses_enumeration_ordinal` retains tmux
3.4's prefilter ordinals instead of 3.7's window/pane counts. Display context
has no `line`. Modern conditional pairs, supported operators, output bounds,
strict duplicate flags, ambiguous target errors, and unsupported status
messages are declared limits. [Stock reads](../README.md#stock-reads) contains
usage and API contracts; [source attribution](attribution.md) records pinned
3.4/3.7 references. Wire evidence still does not identify a client release.

Controlled failures preceded fixes for missing query types/headers, escaped
and malformed formats, undeclared adaptations, checksum-valid malformed
layout replies, and unchanged unknown conditional expressions. A compiler
probe accepts typed field metadata and rejects duplicate spellings. The
format fuzzer checks deterministic expansion/error classification and bounded
output, alongside the existing protocol and terminal fuzzers.

| Gate | Result | Whole-command time | Evidence |
|---|---|---:|---|
| Final mid: native, bindings, types, formatting, generation, integration | PASS | 10.14 s | `_build/stock-reads-final-mid.log` |
| Clang C++23, GCC C++23, Clang C++26 builds and full CTest | PASS; 216 checks per preset, including 190 native cases | 50.32 s | `_build/stock-reads-final-matrix.json` |
| Final ASan/UBSan/LeakSanitizer and controlled negatives | PASS | 32.22 s | `_build/stock-reads-final-sanitizers.log` |
| Strict Doxygen HTML/XML, compiler/language coverage and negatives | PASS; no Doxygen warnings, 1696 callables | 100.81 s | `_build/stock-reads-documentation.log` |
| Clang-tidy and controlled negative | PASS | 255.80 s | `_build/stock-reads-analysis.log` |
| Four instrumented fuzz targets, 8000 runs | PASS | 7.27 s | `_build/stock-reads-fuzzing.log` |
| Offline installed Python/Node consumers and source distributions | PASS | 86.87 s | `_build/stock-reads-packages.log` |
| Fresh standalone source build/install and external C++ consumer | PASS | 92.07 s | `_build/stock-reads-standalone.log` |
| Development rebuild without changed inputs | PASS; no work | 0.11 s | `_build/stock-reads-noop.log` |

The mid loop fits its 30-second budget and narrowly misses the 10-second
stretch. Documentation, analysis, packages, and standalone fit the default
outer budget while missing its stretch. Independent review found and fixed
layout-decoder acceptance and unknown-condition truth behavior; it checked
allocator lifetime, completed-program evidence, session membership history,
typed exposure, and installed consumers. Both stock fixtures load and pass
their declared subsets after the host tmux rebuild to 3.6; neither needed a
rebuild. They retain their locked identities and isolated legacy runtime.

This completes the read/format slice, not full tmux parity. Command queues,
configuration, hooks, broader control/reverse operations, additional terminal
and ownership contracts, MCP discovery, platform evidence, benchmarks, and
the complete objective remain open. The check runner's timeout-report issue
remains a separate follow-up: redirect a requested report before launch and
prove partial stdout/stderr replaces stale success using an owned child,
readiness barrier, bounded deadline, and reaping. No sleep or drain thread is
needed. All changes remain inside `cxx/`; nothing was pushed or published.


## 2026-10-14: Command groups and named wait channels

Clients now own bounded FIFO command queues. `CommandList` prepares every
registered request before effects; targets resolve when each command fires.
Runtime failure discards only the remaining commands in that group.
Operation-owned continuations suspend one queue while other clients progress.
The command catalog carries output and attachment metadata; transports and
the daemon contain no new operation-name branches.

The server owns tmux signal channels and global FIFO locks under
`wait_channel/`. Four entity-local native operations use identities 58–61:
`WaitForSignal`, `SignalWaitChannel`, `LockWaitChannel`, and
`UnlockWaitChannel`. Python sync/async and Node now expose 60 operation
methods. Waiting requests use the bounded waiting lane; ordinary Node
requests continue independently. Local `OperationExecution` metadata replaces
the generator's response-type assumption without changing native v1 framing.

Real tmux 3.4 and 3.7 tests cover startup and later command groups, shared
waits, live targets, failure ordering, literal semicolons, stdout/stderr
delivery, attachment, and cancellation. Observed blank control input or EOF
cancels a ready suspended head before its destructive suffix can fire. Output
streams stay open across a whole group. In-flight resize messages during detachment
no longer interrupt the exit handshake.

Older tested clients cannot acknowledge stdout drain before terminal
activation. Ordinary groups mixing declared printing and attachment therefore
reject before any effects, in either order. `%end` still precedes completion
of a waiting command; a following marker proves actual completion. Config
expansion, hooks, jobs, nested insertion, and an attached output pager remain
unsupported. [Usage and limits](../README.md#command-groups-and-wait-channels)
and [source attribution](attribution.md) describe the supported contracts.

Analysis uses a separate CMake/Ninja preset with target-scoped clang-tidy.
Every required authored unit, both bindings, and generated exposure must have
an analyzer compile step. Successful steps survive interruption; source,
headers, flags, configuration, lock, and tool changes invalidate affected
work. A real two-object fixture proves fatal findings, preservation of prior
objects, configuration/source/lock invalidation, and no-op reuse. Deliberately
skipping the Python binding fails coverage preflight. Header-based targets
disable unused module scanning while retaining compiler dependency tracking.
The check runner now preserves partial output and marks deadline failures
instead of retaining stale success.

| Gate | Result | Whole-command time | Evidence |
|---|---|---:|---|
| Final mid: native, bindings, types, formatting, generation, integration | PASS | 15.89 s | `_build/command-queues-final-mid.log` |
| Clang C++23, GCC C++23, Clang C++26 builds and full CTest | PASS; 231 checks per preset, including 204 native cases; completed builds | 67.67 s | `_build/command-queues-final-matrix.json` |
| ASan/UBSan/LeakSanitizer and controlled negatives | PASS | 196.14 s | `_build/command-queues-sanitizers.log` |
| Four instrumented fuzz targets, 8000 runs | PASS | 3.49 s | `_build/command-queues-fuzzing.log` |
| Offline installed Python/Node consumers and source distributions | PASS | 122.30 s | `_build/command-queues-packages.log` |
| Fresh standalone source build/install and external C++ consumer | PASS | 112.82 s | `_build/command-queues-standalone.log` |
| Native analysis, including installed consumer and fatal probe | PASS; retained successful compile steps | 2.64 s | `_build/command-queues-final-analysis.log` |
| Strict Doxygen HTML/XML, compiler/language coverage and controlled negatives | PASS | 138.05 s | `_build/command-queues-final-documentation.log` |
| Real Ninja failure and invalidation fixture | PASS | 4.13 s | `_build/command-queues-analysis-ninja-probes.log` |
| Deliberately skipped Python binding analysis | PASS; omission rejected | 4.35 s | `_build/command-queues-analysis-coverage-negative.json` |

Cold analysis exceeded 300 seconds before completing its compile graph; the
remaining work passed in 178.12 seconds. The cold compiler matrix completed
all builds but exhausted 300 seconds during the final C++26 tests. Its failure
and partial test log remain in `_build/command-queues-cold-matrix.json` and
`_build/command-queues-cold-cxx26-tests.log`; analysis evidence remains in
`_build/reports/check-analysis-cold-timeout.json` and
`_build/reports/analysis-cold-timeout.log`. These failures are not passing
cold-build evidence. Cold aggregate timing remains open. The final mid and
compiler matrix fit default budgets and miss their stretch targets.
Documentation, sanitizers, packages, and standalone also miss the outer stretch.

Independent review found and fixed protocol phase invalidation, output-stream
reopening, early cancellation ordering, release-sensitive output completion,
stream identities, and undeclared registration metadata. Queue ownership is
private and eagerly established; client destruction retires it before the
terminal. Wait completion does not retain the server or release an acquired
global lock on wrapper disposal.

The host tmux rebuild does not invalidate the isolated 3.4/3.7 fixtures: both
still load their recorded runtimes and pass their declared subsets. No fixture
was rebuilt. Configuration, hooks, broader command/control/reverse support,
remaining terminal and observation contracts, platform evidence, MCP,
benchmarks, and the full architectural sweep remain open. This is a verified
subset, not full tmux parity. All changes stay inside `cxx/`; nothing was pushed,
tagged, or published.

## 2026-10-14: Configuration and hook execution study

The [source-backed study](research/2026-10-14/tmux-cpp/configuration-hooks/report.md)
records ten sources, six findings, and four open questions. Its live source,
quotation, report, and privacy checks pass. Four configuration scenarios on
each owned tmux 3.4/3.7 binary establish nested source ordering, runtime line
failure, whole-file parse failure, and clientless wait/lock rejection. All
eight reference cases pass; owned server endpoints were verified closed.
These are stock reference results, not C++ configuration integration tests.

[The next implementation contract](command_execution.md) separates reusable
definitions, prepared requests, stable queue items, and execution context.
It preserves stored failure-group identity, fresh hook formats, distinct
automatic/explicit hook routes, and post-mutation diagnostic boundaries.
Independent review found no material blocker and supplied those two hook
context clarifications. Configuration, hooks, file acquisition, server-owned
queue execution, and their full compatibility contracts remain unimplemented.

## 2026-10-14: Reusable command definitions

`CommandList` now shares immutable typed definitions. Registration parses each
request once; a const-qualified C++23 factory creates a fresh `PreparedCommand`
for each admission. Definitions outlive their parser and catalog. Cancellation
and execution preserve them. Stored failure groups retain their identities;
initial or resumed failure removes later uses in the same queue while retaining
unrelated groups, diagnostics, and work in other queues. Existing admission
bounds and whole-list validation remain enforced.

Three focused regressions prove reuse, stored failure boundaries, and separate
pending ownership. Restoring the former resumed-failure removal made its new
test fail; the corrected behavior passes. Independent review found no material
ownership, accounting, or iterator defect.

The first documentation gate failed at 300.18 seconds. Its response-file cache
probe forced a second complete compiler inventory. The probe now uses actual
preceding coverage to seed only its controlled profile, checks unchanged reuse
and changed-file invalidation, and restores cache bytes on failure. Controlled
negatives reject a repeated scan and hidden response changes. The first failure
remains in `_build/reusable-commands/`; final evidence is separate.

| Final gate | Result | Whole command |
|---|---|---:|
| Mid: native, both bindings, types, formatting, generation, integration | PASS | 14.34 s |
| Cold documentation and controlled negatives; 1859 callables | PASS | 193.21 s |
| Native analysis, coverage, consumers, and fatal negative | PASS | 189.61 s |
| Sanitizers and controlled negatives | PASS | 75.82 s |
| Four fuzz targets, 8000 runs | PASS | 4.10 s |
| Offline installed packages and consumers | PASS | 85.32 s |
| Fresh standalone build, bindings, install, C++ consumer | PASS | 214.87 s |
| Clang C++23, GCC C++23, Clang C++26 complete matrix | PASS | 108.83 s |

All compiler variants and sanitizers pass 234 CTest entries. Final source
fingerprints match in `_build/reusable-commands-final/`. Budgets were unchanged;
mid and most outer gates still miss their stretch targets. The rebuilt system
tmux 3.6 passed an owned lifecycle check; pinned 3.4/3.7 fixtures retain their
provenance and pass four focused compatibility cases. No fixture rebuild was
needed. This does not declare C++ compatibility with tmux 3.6.

Stable items, owned command contexts, deferred insertion, server-owned queues,
file acquisition, configuration, and hooks remain next steps. Full parity,
remaining terminal and observation contracts, platform evidence, MCP,
benchmarks, and the full architectural sweep remain open. Changes and commits
stay inside `cxx/`; nothing was pushed, tagged, or published.

## 2026-10-14: Owned command contexts

Each queue admission owns optional invoking-client and complete default-target
identities. Commands and resumed continuations borrow that state for one turn.
Repeated definitions retain independent contexts, and caller changes cannot alter
admitted work. Default reads validate the session, exact window membership,
shared window, and pane together. Invalid defaults fall back without changing
observed selection flags; stale claimed clients retain their errors.

Stock selection, splitting, navigation, selected creation, and attachment carry
targets into suffix commands. Selection no-ops and detached creation preserve
defaults. Stock navigation rejects a sole membership; native calls retain their
existing no-op contract. Changed pane selection with ambiguous linked membership
succeeds and clears the default. Activity-based session choice remains open.
Wait and lock reject absent or closed clients before consuming remembered signals
or acquiring locks; signal and unlock permit clientless work. Startup validates
the additional live-query dependencies. Independent reviews found no remaining
blocker in this declared subset.

Focused tests first reproduced lost contexts, stale suffix targets, invalid
client effects, and lone-membership navigation. All 44 focused cases now pass.
The documentation safeguard rejected a duplicated navigation brief, which now
uses a resolved shared contract.

The first sanitizer run failed four existing process deadlines. Instrumented
measurements retained those deadlines and separated imports, assertions,
disposal, and exit. The shared Node TypeScript fixture completed its assertions
and both drains before timing out after JavaScript exit. A checked JavaScript
copy completed in 0.255 seconds under the same 0.9-second bound, with leak
detection enabled. The fixture now uses that JavaScript form. Three instrumented
pytest cases passed once under their unchanged five-second bounds; their
headroom remains a performance concern. Original failures and measurements remain
in `_build/command-context-final/`, `_build/command-context-verified/`, and
`_build/command-context-diagnosis/`.

| Final gate | Result | Whole command |
|---|---|---:|
| Mid: native, both bindings, types, formatting, generation, integration | PASS | 27.83 s |
| Documentation and controlled negatives | PASS | 22.09 s |
| Analysis, coverage, consumers, and controlled diagnostic failure | PASS | 3.53 s |
| Sanitizers, all 251 CTest entries, and three fatal negatives | PASS | 52.32 s |
| Four fuzz targets, 8000 runs | PASS | 5.10 s |
| Offline installed packages and consumers | PASS | 133.57 s |
| Fresh standalone build, bindings, install, C++ consumer | PASS | 154.83 s |
| Clang C++23, GCC C++23, Clang C++26 complete matrix | PASS | 134.94 s |

Each compiler variant passes 251 CTest entries. Final source fingerprints match
in `_build/command-context-complete/`. The native subset is identical to the
earlier cold documentation proof: 1881 callables, 246.22 seconds. The final
documentation run reused that valid inventory and checked all languages afresh.
The analyzer rebuild took 268.05 seconds; the final cached run is shown
above. The separate development prebuild took 28.69 seconds. Budgets were
unchanged; development and cold analysis/documentation have limited headroom.

The rebuilt system tmux 3.6 and pinned 3.4/3.7 fixtures load and pass owned
lifecycles; hashes and fixture provenance match. No rebuild was needed. This
does not add a C++ compatibility claim for tmux 3.6.

Stable queue items and deferred insertion remain next. Configuration, hooks,
source/key/format context, server-owned scheduling, broader terminal and protocol
behavior, platform evidence, MCP, benchmarks, and the full architectural sweep
remain open. Before command-error hooks become visible, reconcile attachment's
failure-current timing: upstream changes current before later terminal failures,
while this adapter updates it after success. This checkpoint does not establish
full tmux parity. Changes stay inside `cxx/`; nothing was pushed or published.

## 2026-10-14: Stable command items and insertion

The command engine now accepts bounded child lists before a caller's suffix.
`CommandQueue::Item` owns one command or diagnostic and its pending resources;
`CommandQueue::Admission` owns copied mutable context independently of item
adjacency and definition failure groups. A private execution turn prepares
complete batches before allocation-free publication. Waiting heads remain ahead
of their children, and a retained insertion tail preserves acceptance order
across incomplete and completing resumptions.

Children inherit input origin and completion ownership while keeping their own
context. The original owner survives until all its commands and descendants
retire, so a parent's completion cannot prematurely release control startup.
Failure still removes later uses of the stored definition group throughout that queue;
independent children, diagnostics, and later submissions survive. Staged work
counts toward the existing item/text bounds. Rejection reserves no space.
Escaping exceptions publish accepted children, retire the consumed failing
group, and propagate without reversing server effects. Queue cancellation
destroys pending resources before their context owners. Insertion outside an
active queue invocation reports `invalid_argument`.

Five initial witnesses failed against the insertion placeholder. Independent
review then exposed reversed insertion across wait turns and an inactive-turn
access. Separate controlled negatives reproduced both before their fixes.
The final 15 queue tests passed; all 230 native tests took 0.51 seconds.
No generic callback executor or unused item-identity registry was added.

All eight configured gates passed against one unchanged source fingerprint.
Evidence is in `_build/command-insertion-final/`; RED and focused native
evidence is in `_build/command-insertion/`.

| Gate | Result | Whole command |
|---|---|---:|
| Mid: native/bindings, lint, types, generation | PASS | 17.45 s |
| Changed-source documentation, 1900 callables and negative probes | PASS | 214.78 s |
| Configured Clang analysis and controlled failures | PASS | 276.62 s |
| ASan/UBSan/LSan, 257 tests and three fatal negatives | PASS | 117.93 s |
| Four instrumented fuzz targets, 8000 runs | PASS | 5.53 s |
| Offline installed Python/Node consumers | PASS | 133.89 s |
| Fresh standalone build/install/consumer | PASS | 173.01 s |
| Development Clang, GCC, optional C++26; 257 tests each | PASS | 161.57 s |

Every default budget passed; documentation and analysis exceed the stretch
target. Analysis retains advisory bugprone/performance diagnostics under its
existing policy; passing its fatal checks is not a zero-warning claim. The
research producer also passed explicit Ruff lint/format, ty, and brief checks.
The source study passed its live check with 14 sources, nine findings, and five
open questions. Its captured contracts remain distinct from product evidence.

System tmux 3.6 and the pinned 3.4/3.7 fixtures again passed loader and owned
lifecycle checks; hashes and fixture provenance match. No rebuild was needed.
This does not declare C++ compatibility with system tmux 3.6.

Configuration and hook products remain unfinished. Next add server scheduling,
file acquisition, startup barriers, and concrete source-file completion before
exposing loading. Dynamic children also need the real route's printing and
attachment admission policy. Hook inheritance, committed events, command hooks,
queued key lists, native post-mutation completion, broader grammar, terminal and
protocol behavior, platform evidence, MCP, benchmarks, and the full application
sweep remain open. The previous attachment failure-current limitation remains.
All changes stay inside `cxx/`; no push or publication is authorized.

## 2026-10-15: Literal source files and owned acquisition

Registered `source-file`/`source` now accepts literal files, `-n`, `-q`, `-t`,
and ordinary-client stdin. The configuration parser validates a whole file
before inserting commands. Entries retain shared filename ownership, physical
source lines, and independent failure groups while sharing one file context.
Nested files inherit a copied target context. Target capture occurs before
acquisition; a failed optional lookup clears the child's current target without
changing its caller.

`SourceFileReader` owns bounded acquisition and retirement. Unattached stock
clients provide file bytes through `ClientFileReads`; attached and clientless
execution use an isolated helper role in the C++ executable. Pipe and pidfd
readiness let another client progress while a local FIFO waits. No worker joins
or upstream executable are involved. A canceled lease can finish observation
before its transport or child retires; successful server shutdown proves that
owned retirement completed within the existing deadline.

The queue admits source diagnostics atomically under its item and byte bounds.
Read errors remain ordinary output, while configuration causes use control
`%config-error` records. Resumption and diagnostic delivery add no command
guards. Ordinary-client files reject declared attachment before inserting their
commands. Unsupported syntax and flags are rejected before file effects.

Focused RED/GREEN cases cover parsing, read ownership, wire streams, target
capture, nested context, and cancellation. Controlled breaks proved diagnostic
admission bounds and default-target capture can fail. Sixteen real tmux 3.4/3.7
source-file cases pass, including stdin and a blocked local read with continued
client progress. The final sanitizer run and each compiler variant pass all
274 CTest entries, including 246 native tests.

All eight configured gates passed against one unchanged source fingerprint in
`_build/source-files-scoped/`. Focused failures and controlled negatives remain
in `_build/configuration-file-checkpoint/`. This checkpoint record is the only
later source change.

| Gate | Result | Whole command |
|---|---|---:|
| Mid: native/bindings, lint, types, generation, integration | PASS | 11.81 s |
| Documentation, 1998 native callables and negative probes | PASS | 100.41 s |
| Configured Clang analysis and controlled failures | PASS | 157.95 s |
| ASan/UBSan/LSan, 274 tests and three fatal negatives | PASS | 98.61 s |
| Four instrumented fuzz targets, 8000 runs | PASS | 3.17 s |
| Offline installed Python/Node consumers | PASS | 50.89 s |
| Fresh standalone build/install/consumer | PASS | 96.24 s |
| Clang C++23, GCC C++23, Clang C++26; 274 tests each | PASS | 129.57 s |

An earlier analysis rebuild reached its unchanged 300-second deadline after
137 of 144 build edges. Its evidence remains in `_build/source-files-validation/`.
The daemon-path definition now applies only to its reader test instead of all
43 native test translation units. Final analysis preserves completed work;
this is not proof that a cold analysis rebuild meets the budget. Advisory
bugprone/performance diagnostics remain under the existing policy. Interrupted
verification evidence is preserved separately from completed results.

Startup configuration, a server-owned queue, the initial-client startup
barrier, full configuration grammar, session cwd policy, and upstream read-error
delivery timing remain open. Read errors currently follow accepted children;
upstream can deliver them during acquisition. Hooks, queued key lists, native
post-mutation completion, broader terminal/protocol behavior, platform evidence,
MCP, benchmarks, and the full application sweep also remain unfinished.
The rebuilt system tmux and pinned fixtures need no rebuild for this checkpoint;
this adds no C++ compatibility claim for the system release. Study files stay
local and outside the commits. No push or publication is authorized.


## 2026-10-15: Server-owned startup configuration

Explicit `serve --config ABS_PATH` selection now runs once through the shared
server command queue. Only its initial stock client waits through nested source
commands and diagnostics. Later stock and native work remains live; disconnecting
the starter preserves server work without transferring the barrier.

Native operation 62 exposes copied startup phases and retained causes through
C++, Python, and Node. Causes preserve valid UTF-8, escape malformed/control
bytes, and obey 256-record/128-KiB bounds. Initial control errors precede command
guards without changing the command exit status. The named
`first_identified_client_starts_configuration` adaptation prevents an older
unidentified socket from stranding startup. Terminal identification adjustments
also survive ordinary attachment and compatibility mode changes.

Real tmux 3.4 and 3.7 regressions reproduced the ordering defect before its fix.
Controlled removal of the initial-client barrier and premature completion of
nested work both failed, then passed after exact source restoration. Native
bounds and malformed-reply tests, genuine binding tests, and independent review
cover this checkpoint. Sanitized Python startup tests use short owned socket
paths to stay within Unix socket limits.

| Configured gate | Result | Whole command |
|---|---|---|
| Native, bindings, types, lint, generation | PASS | 13.23 s |
| Documentation and controlled failures | PASS | 9.98 s |
| Configured analysis and fatal probe | PASS | 1.90 s |
| Instrumented native and binding suites | PASS | 42.76 s |
| Protocol, terminal, and format fuzzing | PASS | 3.42 s |
| Installed native, Python, and Node products | PASS | 81.56 s |
| Independent build and install | PASS | 98.12 s |
| Development, GCC, and C++26 matrix | PASS | 178.71 s |

All eight gates ran against unchanged source. Evidence is retained in
`_build/startup-configuration-checkpoint/`; focused negatives remain in
`_build/startup-configuration/`.

A separate empty-tree analysis completed all 395 build steps in 280.08 seconds
with ten workers. Native/build inputs are identical to the final gates; only
Python fixture socket paths changed afterward. The final 1.90-second analysis
reused those completed steps. Earlier cold timeouts remain recorded separately.
The build now requires the daemon at test linking, allowing test compilation
before daemon completion; a controlled CMake/Ninja ordering probe verifies that
contract. No warnings, coverage, debug settings, or deadlines were relaxed.

Default configuration discovery, ordinary pane error presentation, full grammar,
hooks, cwd policy, and upstream read-error timing remain open. Basic standalone
startup still needs the C++ interactive client, automatic daemon startup, and
normal new/attach defaults. Broader compatibility, observation/recovery,
platform coverage, benchmarks, and the final full-objective audit remain required.
Local study files stay untracked and outside commits. Nothing has been pushed.


## C++ terminal client checkpoint — 2026-10-15

The executable attaches to explicit C++ and declared stock endpoints through
a registered CLI action. A pure interactive protocol owns wire phases;
shared identification and transport preserve the separate one-command role.
The client process owns signal readiness, bounded output, terminfo values,
and fallback restoration. The server retains terminal input and rendering.

Real PTYs against the C++ server and tmux 3.4/3.7 verify keyboard input,
shell-local values and identities across detach/SIGTERM/reattach, program
resize, normal departure feedback, and terminal attributes/file flags after
server death. Missing-target coverage requires the server's real diagnostic.
A forced partial-write test proves one SCM_RIGHTS transfer; a controlled
negative repeats the descriptor and fails that test. Protocol, policy, and
missing-attachment RED evidence remains separate from positive results.

| Configured gate | Result | Whole command |
|---|---|---|
| Native, bindings, types, lint, generation | PASS | 14.34 s |
| Documentation and controlled failures | PASS | 117.36 s |
| Configured analysis and fatal probe | PASS | 4.61 s |
| Instrumented native and binding suites | PASS | 51.27 s |
| Protocol, terminal, and format fuzzing | PASS | 4.95 s |
| Installed native, Python, and Node products | PASS | 54.46 s |
| Independent build and install | PASS | 92.36 s |
| Development, GCC, and C++26 matrix | PASS | 78.33 s |

All eight gates ran against unchanged source. Evidence is retained in
`_build/terminal-client-checkpoint/`; focused tests, review diagnostics, and
controlled negatives remain in `_build/interactive-client/`. A separate full
analysis rebuild passed in 257.85 seconds after the dependency record changed;
the final analysis reused completed objects and analyzed the remaining edits.
No warnings, analysis coverage, or budgets were relaxed.

Automatic startup, default socket discovery, normal bare/new/attach defaults,
interactive release verification, extended terminal features, parent SIGHUP,
server-requested shell execution, and process suspend/continue verification
remain open. Emergency display restoration is best effort. Broader terminal
and command compatibility, observation/recovery, platform coverage, benchmarks,
and the full-objective audit remain required. The complete goal stays active.
Local study files stay untracked and outside commits. Nothing has been pushed.


## Default startup and session defaults — 2026-10-15

Bare invocation now selects an owned endpoint, starts the same C++ executable
when absent, and creates an attached shell. Registered new/attach actions share
pure validation and typed stock operations. Detached creation needs no terminal;
`-N` and native controllers remain connect-only. Names, activity, and initial
PTY geometry belong to the session operations rather than transport branches.

Startup uses an owned lock and a gated pidfd handoff. Readiness commits daemon
persistence after listener and first-client admission; it does not prove startup
configuration completion. The intermediate is collected before the client
returns. Cancellation before commitment retires only startup-owned processes.
Manual serving participates in the same lock. Pane programs close unrelated
inherited descriptors without changing their parent's copies.

Focused RED/GREEN evidence covers default names/selection, fresh initial
geometry, flag-dependent attachment admission, concurrent starters, stale and
unsafe paths, cancellation, daemon parentage, and foreground lock contention.
A private-handoff probe preserves IO/protocol/EOF classification and proves
unexpected descriptor closure. Real PTYs cover bare stock 3.4/3.7 startup and
C++ attachment/resume to both declared stock releases. Installed-wheel startup
proves executable identity, persistence, and owned shutdown.

| Configured gate | Result | Whole command |
|---|---|---:|
| Native, bindings, types, lint, generation | PASS | 14.01 s |
| Documentation and controlled failures | PASS | 120.04 s |
| Configured analysis and fatal probe | PASS | 10.00 s |
| Instrumented native and binding suites | PASS | 50.67 s |
| Protocol, terminal, and format fuzzing | PASS | 4.94 s |
| Installed native, Python, and Node products | PASS | 58.26 s |
| Independent build and install | PASS | 104.26 s |
| Clang C++23, GCC C++23, Clang C++26 | PASS | 65.35 s |

All eight gates passed against unchanged source in `_build/default-startup-final/`;
focused negatives remain in `_build/default-startup/`. Each compiler variant
passed 320 CTest entries, including 289 native tests. Documentation and fresh
standalone builds remain above stretch targets while meeting default budgets.
Only this checkpoint record and the next-slice plan changed after those gates;
strict documentation checks also cover those reporting changes.

Ordinary window creation, natural shell-exit cleanup, and the client command
prompt are the next interactive gaps. Default configuration discovery, full
shell/cwd policy, hooks, broader terminal/protocol behavior, recovery, platform
coverage, MCP, benchmarks, and the complete architectural sweep remain open.
The full objective stays active. Study files remain untracked and excluded from
commits. Nothing has been pushed.

## Ordinary window creation — 2026-10-15

`C-b c` and stock `new-window` now share typed creation and selection.
Creation remains separate from selection; native wire fields and explicit
Python/Node signatures retain their contracts. Omitted stock targets use live
queued context, the invoking attachment, then session activity. Creation owns
first-free indices, bounded literal initial names, and pre-spawn PTY geometry.
Both adapters reuse one captured size for creation and selection.

Key metadata declares every prerequisite. A failed action consumes its key
after completed effects while retaining suffix bytes and the original error.
Native tests prove same-read routing, sparse indices, detached context, linked
geometry, and pre-effect rejection. Controlled changes prove sizing forwarding,
all-prerequisite validation, and post-creation retry protection. Real tmux 3.4
and 3.7 clients exercise default creation and interactive prefix-c.

The naming port preserves donor notices in source, native installs, and Python
wheels. Controlled archives reject missing or altered notices. The canonical
notice is visible to Git and included in the frozen source fingerprint.

| Configured gate | Result | Whole command |
|---|---|---:|
| Native, bindings, types, lint, generation | PASS | 15.86 s |
| Documentation and controlled failures | PASS | 11.89 s |
| Configured analysis and fatal probe | PASS | 2.57 s |
| Instrumented native and binding suites | PASS | 52.06 s |
| Protocol, terminal, and format fuzzing | PASS | 5.15 s |
| Installed native, Python, and Node products | PASS | 64.47 s |
| Independent build and install | PASS | 102.26 s |
| Clang C++23, GCC C++23, Clang C++26 | PASS | 159.53 s |

All eight gates passed against unchanged source in `_build/window-creation-final/`.
Each compiler variant passed 331 CTest entries, including 300 native tests.
The complete gate campaign took 414.20 seconds; each configured gate met its
own budget. Fresh build/package/compiler checks remain above stretch targets.
A separate changed-line review found no material issue; it does not establish
full terminal fidelity, exhaustive naming differentials, or platform coverage.
Only this checkpoint record and the next-slice plan changed after those gates;
strict documentation checks also cover those reporting changes.

Natural shell-exit cleanup and the client command prompt remain interactive
gaps. Configuration discovery, shell/cwd policy, hooks, protocol detection,
recovery, platform coverage, MCP, benchmarks, and the complete architectural
sweep remain open. The full objective stays active. Study files remain
untracked and excluded from commits. Nothing has been pushed.

## Natural pane exit — 2026-10-15

`PaneExit` separates completed-child collection, bounded PTY draining, final
output publication, and graph retirement. Completed panes receive one PTY
service pass per daemon turn. Native waiters can consume a final match before
removal; control feeds share publication turns and copy final bytes into
bounded queues. Publication does not prove remote receipt or final rendering.

Window-owned removal preserves survivor geometry, active selection, zoom,
and linked views. Empty shared windows lose every membership; only empty
sessions close. Client departure retains explicit-detach versus session-exit
meaning. An unusable terminal disconnects only its client during destruction.
The automatically launched daemon retires after sessions and connections end;
explicit serving remains available.

Native and real C++/tmux 3.4/3.7 tests cover both child/PTY completion orders,
multi-turn final output, shared-window cascades, descendant-held slave
descriptors, normal exit status, terminal restoration, and owned cleanup.
Controlled negatives prove final-drain publication, runnable collection,
fair output turns, and departure reset. Independent changed-line review and
a five-file scheduling supplement found no remaining material issue.

| Configured gate | Result | Whole command |
|---|---|---:|
| Native, bindings, types, lint, generation | PASS | 16.82 s |
| Documentation and controlled failures | PASS | 130.48 s |
| Configured analysis and fatal probe | PASS | 43.34 s |
| Instrumented native and binding suites | PASS | 59.94 s |
| Protocol, terminal, and format fuzzing | PASS | 5.02 s |
| Installed native, Python, and Node products | PASS | 64.81 s |
| Independent build and install | PASS | 98.78 s |
| Clang C++23, GCC C++23, Clang C++26 | PASS | 63.81 s |

All eight gates passed against unchanged source in
`_build/pane-exit-compatibility-final/`. Each compiler passed 342 CTest entries,
including 311 native tests. The full campaign took 483.39 seconds; each
configured gate met its own budget. Fresh analysis, documentation, and build
checks remain above stretch targets. The first documentation attempt caught
a second sentence inside a brief; separating its necessary contract detail
fixed the failure without changing policy.

The compatibility review caught stale declarations for control departure,
prefix-c, new-window defaults, and optional attachment targets. The corrected
assertions failed before their declarations were updated; the final campaign
includes those corrections. Support tiers and reverse-role limits retain
their declared scope.

Only this checkpoint record and the next-slice plan changed after the gates;
strict documentation checks also cover those reporting changes. Retain-on-exit,
respawning, exit hooks, and broader descendant cleanup remain open. A shared-state
retirement error still stops the daemon with a failure status.

The client command prompt is next. Configuration discovery, shell/cwd policy,
hooks, broader protocol detection, observation recovery, platform coverage,
MCP, benchmarks, and the full architectural sweep remain required. The complete
goal stays active. All 48 pre-existing study files remain untracked and excluded
from commits. Nothing has been pushed.


## Catalog-owned compatibility checkpoint

All 29 stock command descriptions now own their supported syntax and borrow
shared limits from their existing tmux components. Registration freezes one
canonical description per command; aliases retain the same execution identity.
Invalid syntax or empty notes reject before reserving spellings. Key discovery
visits the existing immutable table storage directly.

Accepted-client identification and attachment use the same report assembler.
It reads registered command descriptions and interactive keys, then retains
adaptations from the authoritative client report. Profiles, codecs, and role
policy retain wire, release, mode, and adaptation responsibilities. Reverse-role
declarations remain independent.

A full-catalog codec regression caught the native 128-entry limit before the
correction. Complete key lines now share entries bounded by the existing
512-byte note limit. Neither wire bound increased, and no key is truncated.
Both profiles round-trip all three report modes. Five isolated omissions prove
metadata rejection, canonical discovery, key discovery, attachment assembly,
and dynamic adaptation retention; their positive controls also pass.

| Configured gate | Result | Whole command |
|---|---|---:|
| Native, bindings, types, lint, generation | PASS | 15.22 s |
| Strict documentation and controlled failures | PASS | 116.28 s |
| Configured analysis and fatal probe | PASS | 250.64 s |
| Instrumented native and binding suites | PASS | 154.76 s |
| Protocol, terminal, and format fuzzing | PASS | 4.89 s |
| Installed native, Python, and Node products | PASS | 80.24 s |
| Independent build and install | PASS | 101.35 s |
| Clang C++23, GCC C++23, Clang C++26 | PASS | 227.24 s |

All eight gates passed against unchanged source in
`_build/catalog-support-final/`. Each compiler passed 348 CTest entries,
including 317 native tests. The complete campaign took 951.01 seconds;
each configured gate met its own budget. The analysis rebuild and other fresh
outer checks remain above stretch targets. Independent changed-line review
found no remaining material defect after the codec correction.

A minor wording follow-up remains: control policy names `wait-for` when
explaining early end guards, including custom catalogs without that spelling.
The publication rule belongs to protocol policy; its wording should distinguish
availability from the behavior of a supported suspended command.

The registered command prompt remains unfinished. Its next backing component
must distinguish command output from program history, preserve display freshness
across source changes, and define explicit native schema evolution. Configuration,
hooks, broader protocol detection, observation recovery, platform coverage, MCP,
benchmarks, and the complete architectural sweep remain required. The full goal
stays active. All 48 pre-existing research files remain excluded from commits.
Nothing has been pushed.

## Command-output backing checkpoint

`PaneCopyMode` now owns navigation and its optional `PaneCommandOutput` parser
under one cancellation lifetime. Printed output retains parser continuation,
styles, and bounded rows without entering the program parser, PTY observation,
or program-input queue. The parser keeps entry geometry while the copy view
reflows independently. Appends map surviving physical source slots through
reflow and exact prefix eviction; overwritten text has no content identity.

Copy snapshots distinguish `ProgramHistorySource` from `CommandOutputSource`.
Python exposes their union; Node exposes a discriminated union and exact integer
revisions. Native wire version 2 carries only the selected source's evidence.
Bundled controllers and daemon require matching rebuilds; version-1 native peers
reject before effects. Stock tmux profiles retain their independent wire version.
Pane-owned display freshness no longer combines independent parser sequences.

Terminal retention now reports exact cumulative row loss and history clears.
The deterministic external libvterm bridge also retains outgoing primary rows
when a full-height upward scroll bypasses its usual move callback. Direct erase
and alternate screens remain distinct. Locked source and generated digests
verify the transformation. Controlled failures prove this repair, first-append
parser failure retention, coordinate mapping, source validation, and freshness.

The analysis gate uses the locked official `run-clang-tidy` driver with actual
CMake compile commands and generated prerequisites. It verifies every completed
source and analyzer argument, then checks the installed consumer. A fatal probe
exercises the driver itself. A typed required-event helper removes unchecked
queue-test unwraps while preserving outcomes, ordering, absence, and exceptions.
This avoids duplicate object compilation in analysis without reducing checks,
source coverage, native build coverage, or the five-minute deadline.

| Configured gate | Result | Whole command |
|---|---|---:|
| Native, bindings, types, lint, generation | PASS | 17.90 s |
| Strict documentation and controlled failures | PASS | 141.23 s |
| Configured analysis and fatal probe | PASS | 248.48 s |
| Instrumented native and binding suites | PASS | 150.02 s |
| Protocol, terminal, and format fuzzing | PASS | 5.34 s |
| Installed native, Python, and Node products | PASS | 104.42 s |
| Independent build and install | PASS | 108.89 s |
| Clang C++23, GCC C++23, Clang C++26 | PASS | 176.50 s |

All eight gates passed against unchanged source in `_build/command-output-final/`.
Each compiler passed 367 CTest entries; documentation inventoried 2,352 native
callables. Analysis audited all 382 expected sources and retained its existing
nonfatal diagnostic policy. Independent changed-line and diagnostic reviews found
no material defect in this slice. Every configured gate met its budget; several
outer checks remain above stretch targets.

This completes internal backing P0 only. Prompt editing, registered opening,
attached command scheduling, output delivery, and real-client acceptance remain
P1-P4 work. The complete objective remains active. All 48 pre-existing research
files remain excluded from commits. Nothing has been pushed.

## Client prompt editing and status checkpoint

`ClientPrompt` owns a bounded UTF-8 command, scalar-boundary cursor, copied
targets, and recall position. `PromptHistory` retains up to 100 accepted lines
and 1 MiB across clients. Invalid or oversized edits leave state unchanged;
Backspace can repair a full command. Recall remains usable after shared history
eviction, and accepted text enters history once before command parsing.

`Client` owns prompt/message lifetimes and status freshness. Literal rendering
uses the locked parser's cell widths, clips whole glyphs, and renders control
bytes visibly. Status overlays preserve pending pane changes while programs
continue independently. A rejected output admission leaves redraw work pending;
dismissing status reveals the current pane. Delete decoding preserves modifiers
and fragmented input spans.

Focused negative cases proved missing Delete decoding, history navigation,
capacity rejection, scalar deletion, and documentation detail boundaries.
Native tests cover literal controls, wide/combining cells at narrow widths,
client isolation, close/reopen freshness, and failed output admission. Fresh
independent review found no material defect or deferred minor finding.

| Configured gate | Result | Whole command |
|---|---|---:|
| Native, bindings, types, lint, generation | PASS | 15.75 s |
| Strict documentation and controlled failures | PASS | 126.72 s |
| Configured analysis and fatal probe | PASS | 227.22 s |
| Instrumented native and binding suites | PASS | 126.77 s |
| Protocol, terminal, and format fuzzing | PASS | 4.87 s |
| Installed native, Python, and Node products | PASS | 57.59 s |
| Independent build and install | PASS | 97.27 s |
| Clang C++23, GCC C++23, Clang C++26 | PASS | 152.65 s |

All eight gates passed against unchanged source in `_build/client-prompt-final/`.
Each compiler passed 380 CTest entries. Documentation inventoried 2,392 native
callables; analysis verified completion for all 387 expected sources. Changed-file
diagnostics were reviewed under the existing nonfatal policy. Every gate met
its budget; several outer checks remain above stretch targets.

Only this checkpoint record and the P1 status in `GOAL.md` changed after those
gates. Registered opening, attached command scheduling, output/message delivery,
and real-client prompt acceptance remain P2-P4 work. `C-b :` is not usable yet.
The complete objective remains active. All 48 pre-existing research files remain
excluded from commits. Nothing has been pushed.


## Registered command prompt checkpoint

`C-b :` now opens the default `command-prompt`, submits registered commands,
and displays printed results through pane view mode. `ClientStatus` owns
editing and recoverable feedback; `PromptEdit` owns one completion lease without
retaining its client. Typed client-action prerequisites and canonical command
prerequisites validate before the catalogs freeze. No operation-specific
transport or event-loop dispatch was added.

`CommandCompletion` observes the exact admission root through inserted
children and caller commands. Opening, editing, and command retirement have
separate lifetimes. Retained suffix keys wait through file acquisition and
nested waits; unrelated queues and PTYs continue. Decoder deadlines remain
separate from command ownership and the retained input bound.

Parse feedback stays on the editing terminal and preserves an external caller,
including at queue capacity. Runtime command errors retain their existing
failure-group semantics. Losing an ordinary attachment stops command execution
before further effects or output; the existing departure handler cancels its
queue and performs the normal exit/detach handshake. An external invoking queue
receives editor closure independently of the editing terminal's departure.

Focused native and real-client checks cover queue capacity, exact root identity,
waiting descendants, captured targets, startup groups, independent editors,
same-read pane selection and input, sourced waits, and terminal restoration.
Four failing departure cases reproduced the reviewed lifecycle defect before
its correction; all twelve C++/tmux 3.4/3.7 departure cases then passed. A
controlled early-input mutation also fails the root-ownership contracts.
Independent integration review and its corrective recheck found no remaining
material or minor finding.

| Configured gate | Result | Whole command |
|---|---|---:|
| Native, bindings, types, lint, generation | PASS | 18.69 s |
| Strict documentation and controlled failures | PASS | 165.66 s |
| Configured analysis and fatal probe | PASS | 273.65 s |
| Instrumented native and binding suites | PASS | 137.10 s |
| Protocol, terminal, and format fuzzing | PASS | 5.38 s |
| Installed native, Python, and Node products | PASS | 61.86 s |
| Independent build and install | PASS | 102.24 s |
| Clang C++23, GCC C++23, Clang C++26 | PASS | 188.85 s |

All eight gates passed against unchanged source in
`_build/client-prompt-integration/final-checks/`. Each compiler passed all
400 CTest entries. Documentation inventoried 2,452 native callables; analysis
verified all 397 expected translation units. Introduced-line diagnostics were
reviewed under the unchanged nonfatal policy. Each configured gate met its
budget; several outer checks remain above stretch targets.

Only checkpoint/status prose in `GOAL.md`, this record, and the implementation
plan changed after the gates. Native, binding, test, generation, and callable
inputs remain identical to the verified source. The docs preview still runs in
the background and serves the regenerated API documentation.

This completes prompt integration P2-P4. The complete objective remains active:
configuration grammar and hooks, broader compatibility and observation recovery,
platform coverage, discovery, benchmarks, and the final architectural audit
remain open. All 48 pre-existing acquisition research files remain untouched.
Nothing has been committed or pushed for this integration.


## Hook catalog and ownership checkpoint

`HookCatalog` combines immutable session, window, and pane declarations.
`HookTable` owns bounded local command arrays on those entities, with global
session and window defaults. `ServerHookTables` resolves live identities and
linked memberships without parent pointers. Empty local arrays hide inherited
members; selected definitions survive owner removal. Delivery, commands, and
binding APIs remain H2-H5 work.

The queue now admits several separately parsed lists atomically with one
mutable context and their original failure groups. Later members retain target
changes across waits and failure; the caller keeps its separate target.
Admission bounds include existing and staged work. Empty members, independent
completion, and cancellation preserve their ownership boundaries.

Thirty-five focused native tests passed: twenty queue tests and fifteen hook
storage, catalog, and owner tests. The new target-sharing and capacity tests
first detected stale member context and partial admission. Existing controlled
assignment, scope-validation, and analyzer failures remain covered. Independent
review found no issue in the admission change. Nonfatal analysis findings were
reviewed without adding suppressions.

The reference study records 26 cases on real tmux 3.4/3.7 binaries, including
shared member targets after failure and separate caller context. Its check
returned `ok: true` for 22 sources and nine findings; six research items remain
open. C++ hook delivery remains unimplemented.

| Configured gate | Result | Whole command |
|---|---|---:|
| Native, bindings, types, lint, generation | PASS | 16.85 s |
| Strict documentation and controlled failures | PASS | 161.62 s |
| Configured analysis and fatal probe | PASS | 224.46 s |
| Instrumented native and binding suites | PASS | 162.25 s |
| Protocol, terminal, and format fuzzing | PASS | 5.22 s |
| Installed native, Python, and Node products | PASS | 70.50 s |
| Independent build and install | PASS | 106.31 s |
| Clang C++23, GCC C++23, Clang C++26 | PASS | 145.13 s |

All eight gates passed. Mid evidence is retained in
`_build/hook-runtime/member-admission/final-focused.json`; the remaining gates
ran against unchanged source in that directory's `checks/`. Each compiler and
the sanitizer suite passed 417 CTest entries. Analysis verified all 403 expected
units; documentation covered 2497 authored callables and its controlled failures.
Every gate met its existing budget.

All 154 observed wheel-staging paths stayed inside the disposable project
workspace. The detached documentation server still serves the current HTML.
Only this checkpoint and `GOAL.md` status/next-step prose changed after the gates.

Next, connect committed events, live target and assignment lookup, suppression,
and bounded diagnostics. Server work must progress independently of startup
configuration.
Native completion remains the primary effect, independently of later hooks.
The complete objective stays active. All 48 pre-existing acquisition research
files remain untouched. Nothing has been committed or pushed.

## Domain reference checkpoint

The default Doxygen site presents Server, Sessions, Window links, Windows,
Panes, Clients, and related concepts. Each group explains ownership and links
its public types and operations. Operation summaries reuse canonical contracts.
Anonymous namespaces remain in the separate internal reference and complete
coverage inventory; they are absent from public navigation and search.

The reader layout provides light and dark colors, one navigation sidebar, and
a stacked narrow layout. Browser checks verified search, operation links,
internal-reference access, and a 390-pixel layout without horizontal overflow
or header overlap. Independent review found no remaining material issue.

Native changes in this slice contain only comments and whitespace. The binding
generator now excludes trailing Doxygen commands from brief prose; its focused
regression failed before the fix and passes afterward. Generated Python and
Node declarations match their starting contents.

| Check | Result | Whole command |
|---|---|---:|
| Incremental native and binding build | PASS | 4.18 s |
| Native, bindings, types, lint, formatting, generation, integration | PASS | 17.86 s |
| Documentation and controlled failures; 2497 native callables | PASS | 148.37 s |
| Installed native, Python, and Node products | PASS | 109.05 s |

Both Doxygen warning logs are empty. Controlled reader probes reject anonymous
search entries, missing session operations, and missing search initialization.
Evidence and screenshots are retained under `_build/docs-redesign/`. The
detached preview server continues serving the public and internal references.

Analysis, sanitizers, fuzzing, standalone, and the compiler matrix were not
rerun for this documentation and generator slice. Their earlier checkpoint is
separate evidence. Hook delivery H2-H5 and the complete objective remain open.
Pre-existing research and unrelated edits remain intact. Nothing was committed
or pushed.

## Session hook event delivery checkpoint

Session creation, rename, and closure now capture committed subject facts and
enter the server command queue independently of the triggering operation and
startup completion. Delivery revalidates the candidate target, selects current
assignments, and atomically admits the selected members. Waiting members keep
their original definitions and shared context. Suppression belongs to the
currently executing server-queue hook; an outside mutation during suspension
can still produce an event.

Bounded hook diagnostics retain admission, selection, command, and sourced-file
failures without reversing the primary mutation. Fresh independent review found
lost sourced-file diagnostics and early release of the captured-text charge.
Both regressions failed before the fixes and passed afterward. Real helper
processes exercise missing-file and malformed-configuration failures; later
hook work still completes. Capacity checks retain captured text through normal
completion or cancellation. All 51 focused tests passed in 0.054 seconds.

| Check | Result | Whole command |
|---|---|---:|
| Native, bindings, types, lint, formatting, generation, integration | PASS | 16.82 s |
| Documentation, callable coverage, and controlled failures | PASS | 131.78 s |
| Static analysis and controlled rejection | PASS | 214.69 s |
| Sanitized native/binding suites and controlled failures | PASS | 198.50 s |
| Protocol and terminal fuzzing | PASS | 4.98 s |
| Installed native, Python, and Node products | PASS | 60.87 s |
| Independent standalone build and consumers | PASS | 103.04 s |
| Development, GCC, and newer-standard configure/build/test matrix | PASS | 219.52 s |

Each compiler preset passed 430 CTest entries. Analysis completed all 407
expected translation units. Documentation covered 2,527 authored C++ callables;
both Doxygen warning logs are empty. Every gate met its unchanged budget.
Verification inputs remained unchanged through the run. Reports and controlled
failures are retained under `_build/hook-runtime/event-delivery/`.

H2 remains open for session-window selection, shared-window layout and pane
selection, window rename/resize, and pane-mode events. H3-H5 still require
public assignments, command after-hooks, key lists, completion, and binding
diagnostics. Real-daemon closure-hook shutdown and other-client progress need
product-level verification once those assignment routes exist. Mutation during
a resumed hook continuation also needs direct coverage. Internal delivery does
not establish public hook support or complete stock-tmux compatibility.

All 155 pre-existing research files remain unchanged. The public and internal
documentation previews still return HTTP 200. Nothing was staged, committed,
or pushed; the complete implementation objective remains active.


## Entity hook event delivery checkpoint

Nine entity-owned declarations now produce ordered events for session lifecycle
and selection, window rename/layout/size/pane selection, and pane-mode changes.
Shared server operations capture immutable subject facts; delivery resolves
live targets and inherited assignments. Linked-window targets prefer the most
recent containing session, its selected matching link, then its lowest index.
Split, zoom, resize, unlink, natural exit, and command-output delivery share
those producers. Accepted unchanged renames and clamped pane resizes preserve
stock notification behavior without inventing metadata revisions.

Independent review identified missing mode-teardown events and zoomed-resize
layout notifications. Four regressions failed before the fixes; all 25 focused
hook-event and pane-exit cases now pass in 0.25 seconds. Canonical server pane
retirement clears copy/view mode before erasing captured facts. A zoomed resize
emits logical unzoom/rezoom notifications while committing final geometry once.
Owned tmux 3.4 and 3.7 probes confirm three layout events followed by resize,
and a mode event when deleting a session in copy mode. Named signals establish
completion; the probes use no sleeps or retries.

| Check | Result | Whole command |
|---|---|---:|
| Native, bindings, types, lint, formatting, generation, integration | PASS | 18.85 s |
| Documentation, callable coverage, and controlled failures | PASS | 155.68 s |
| Static analysis and controlled rejection | PASS | 251.45 s |
| Sanitized native/binding suites and controlled failures | PASS | 130.72 s |
| Protocol, terminal, and format fuzzing | PASS | 5.00 s |
| Installed native, Python, and Node products | PASS | 64.73 s |
| Independent standalone build and consumers | PASS | 103.69 s |
| Development, GCC, and newer-standard configure/build/test matrix | PASS | 143.16 s |

Each compiler preset and the sanitizer suite passed 438 CTest entries. Analysis
completed all 407 expected translation units. Documentation covered 2,541
C++ callables with empty internal and reader Doxygen warning logs. All eight
gates met their unchanged budgets. The 1,676 verification inputs remained
unchanged throughout the run; the 155 existing research files are preserved.
Reports, input hashes, reference-binary hashes, and RED-to-GREEN evidence remain
under `_build/hook-runtime/entity-events/`. The final documentation update changes
only this checkpoint record and `GOAL.md` after verification.

Rulings: keep event effects on authoritative server mutations, preserve accepted
no-op notifications, and retain the existing natural-exit policy for a surviving
zoom target. That policy differs from stock tmux's unzoom and requires an explicit
compatibility declaration before public hooks. Private server lifecycle methods
own retirement admission; raw state stores no parent backpointer. The existing
single copy/view-mode model is not a general tmux mode stack. Review left no
Critical or Important findings unresolved and deferred no Minor findings.

H2 is complete; H3-H5 and the full application objective remain open. Public hook
operations, stock adapters, command after-hooks/formats, configurable key lists,
and binding completion/diagnostics still require implementation and verification.
No commit, staging, push, tag, publication, or parent-tree change occurred.

## Hook operation foundation checkpoint

Reusable command definitions now retain canonical names and exact decoded
arguments. Prepared executions share immutable inspection data while owning
their typed requests. Hook and queue quotas charge both representations;
command input limits remain unchanged. Each `Server` owns its frozen API
catalogs, and daemon routes borrow that same instance.

Three regressions failed before the implementation: missing inspectable
arguments after definition destruction, uncharged hook storage, and uncharged
queue storage. All 77 focused command, queue, and hook tests passed afterward.

| Check | Result | Whole command |
|---|---|---:|
| Native, bindings, types, lint, formatting, generation, integration | PASS | 17.19 s |
| Documentation, callable coverage, and controlled failures | PASS | 178.40 s |
| Static analysis and controlled rejection | PASS | 242.49 s |
| Sanitized native/binding suites and controlled failures | PASS | 64.52 s |
| Protocol, terminal, and format fuzzing | PASS | 4.77 s |
| Installed native, Python, and Node products | PASS | 66.04 s |
| Independent standalone build and consumers | PASS | 110.52 s |
| Development, GCC, and newer-standard configure/build/test matrix | PASS | 57.99 s |

An initial sanitizer run timed out the combined terminal-client/prompt entry.
Instrumented runs passed all 34 cases; no individual hang reproduced. The two
components now have separate CTest entries with the unchanged five-second
limit and all original cases. Sanitized terminal and prompt suites passed in
1.35 and 2.78 seconds respectively. Every compiler preset and sanitizers passed
440 CTest entries. The earlier full compiler rebuild and test matrix passed
in 243.60 seconds before this test-registration-only change.

Documentation covered 2,546 C++ callables with empty Doxygen warning logs;
analysis completed all 407 expected units. Those checks preceded the CTest
registration split; production sources remained unchanged. The final run kept
all 1,050 verification inputs unchanged. Reports and controlled-failure evidence
remain under `_build/hook-runtime/hook-operations/`. Only this checkpoint,
`GOAL.md`, and the README's storage-limit explanation changed afterward.

H3 operations, stock adapters, and independent review remain pending; H4-H5
and the complete application objective remain active. Nothing was staged,
committed, or pushed, and the parent source tree remains unchanged.


## Hook assignment core checkpoint

The in-process `Server` now assigns, appends, replaces or removes indexed
members, unsets, and inspects hooks. Each implementation has its own file.
Explicit owner selectors distinguish session, window, and pane identities.
Inspection copies supported names, inheritance scopes, sparse indices, canonical
command names, and exact argument bytes. Absent overrides, empty arrays, and
occupied empty bodies remain distinct.

Supported-name and live-owner checks precede command preparation. Invalid
bodies preserve existing assignments. Hook bodies use the server-owned command
catalog; empty hook text produces an empty definition without changing the
control parser's empty-line rejection. Existing storage quotas remain unchanged.

Three new behavioral tests failed before implementation. The focused hook and
command suites then passed all 82 cases in 0.167 seconds. The tests exercise
real entity events and buffer effects, sparse edits and inheritance, caller
storage disposal, invalid bodies, unsupported triggers, scopes, and stale owners.

| Gate | Result | Seconds |
|---|---|---:|
| Clang, GCC, newer-standard matrix | PASS, 443 CTest entries per preset | 250.120 |
| Final mid loop | PASS | 16.784 |
| Documentation | PASS, 2572 authored C++ callables | 169.807 |
| Analysis | PASS, 414 translation units | 229.846 |
| Sanitizers | PASS | 143.255 |
| Fuzzing | PASS | 4.782 |
| Installed packages | PASS | 69.476 |
| Standalone source | PASS | 116.742 |

The brevity gate rejected one three-line detail block; the corrected contract
retains both empty-state and atomic-rejection semantics. Both Doxygen warning
logs are empty, and the reader reference excludes anonymous namespaces.

Analysis initially exceeded its 300-second budget after 327 units. A comparison
of twenty units took 49.410 seconds with ten workers and 54.045 with five. The
instrumented full rerun passed with unchanged checks, workers, and budget; the
original slowdown remains unexplained. Advisory diagnostics remain. Review added
one missing optional-presence assertion in a test; the subsequent mid loop,
three sanitized hook cases, and focused analysis passed.

Native operation registration, connection codecs, language exposure, stock
adapters, real-daemon waiting/closure proofs, and independent H3 review remain
pending. This checkpoint does not advertise client-facing hook support.
No commits or pushes were made.


## Native hook operations checkpoint

Six entity-owned operations now expose assignment and inspection through the
shared C++ connection and both bindings. Explicit global/session/window/pane
owners retain scope; snapshots preserve absent overrides, empty arrays, sparse
members, canonical names, and exact argument bytes. Native decoding rejects
wrong owners, malformed counts/scopes, unordered members, and impossible append
results before returning values. Dispatch remains catalog lookup and invocation.

Registered-operation and binding tests failed before implementation. Malformed
reply regressions caught scope narrowing and an impossible append result. The
existing native fuzzer now exercises hook snapshots; a deliberately disabled
scope validator made its malformed seed fail, and restoration passed both seeds.

| Gate | Result | Seconds |
|---|---|---:|
| Clang, GCC, C++26 matrix | PASS, 447 CTest entries per preset | 65.311 |
| Mid | PASS | 17.684 |
| Documentation | PASS | 148.328 |
| Analysis | PASS | 264.970 |
| Sanitizers | PASS | 127.569 |
| Fuzzing | PASS | 5.570 |
| Installed packages | PASS | 101.203 |
| Standalone source | PASS | 145.570 |

Documentation covers 2,644 authored C++ callables; both Doxygen warning logs are
empty. Analysis completed all 423 units; advisory diagnostics remain. Installed
Python and Node Current/LTS consumers assign, inspect, and execute hooks on one
daemon. The standalone gate rebuilt an isolated source copy with both bindings.

An earlier aggregate compiler run reached its 300-second deadline during C++26
tests after rebuilding GCC and C++26. The table records the subsequent complete
run using those build outputs; no budget was raised. All 1,083 verification
inputs remained unchanged through the final gates. Only checkpoint prose and
the README example changed afterward. Evidence remains under
`_build/hook-runtime/hook-operations/task-2-native/`.

H3 still needs stock adapters, real waiting/closing execution proofs, and its
independent review. H4-H5 and the complete application objective remain active.
The example uses signaling; it does not claim support for waiting hook bodies
or public hook-failure diagnostics. Nothing was staged, committed, or pushed.

## Stock hook command checkpoint

`set-hook` and `show-hooks` now translate registered flags and execution-time
targets into the shared typed hook operations. Inspection preserves absent
overrides, empty arrays, sparse members, and exact decoded arguments. Command
display reuses the existing window-name escaping rules. Transports and the
event loop contain no hook-command branches.

Four native regressions failed before implementation. Real unmodified tmux
3.4 and 3.7 clients and reference servers verify assignment, inspection,
linked-window scope, and committed hook effects. Named compatibility quirks
declare atomic failed updates, modern variable-prefix escaping, and the
existing surviving-zoom policy after natural pane exit. Literal argument
execution agrees across both references despite their display difference.

| Gate | Result | Seconds |
|---|---|---:|
| Clang, GCC, C++26 matrix | PASS, 453 CTest entries per preset | 76.855 |
| Mid | PASS | 17.488 |
| Documentation | PASS | 176.110 |
| Analysis | PASS | 233.560 |
| Sanitizers | PASS | 82.690 |
| Fuzzing | PASS | 5.239 |
| Installed packages | PASS | 79.564 |
| Standalone source | PASS | 123.297 |

All 1,097 input hashes remained unchanged through these gates. Both Doxygen
warning logs are empty. An earlier mid run exceeded its 30-second limit;
the measured component run and final run completed within the unchanged
budget. That original slowdown remains unexplained. Evidence is retained in
`_build/hook-runtime/hook-operations/task-3-stock/`.

H3 still requires production waiting and closing-hook proofs and independent
review. H4-H5 and the full objective remain unfinished. No files were staged,
committed, or pushed.

## Hook runtime checkpoint

H3 is complete. Real FIFO-backed `source-file` hook bodies retain their selected
commands while another client replaces the assignment and continues to mutate
state. Shutdown cancels pending acquisition. A closing hook keeps an
automatically launched daemon alive after its final session and connection end,
then permits normal exit after its commands finish. Removing the server-queue
exit condition made that regression fail; restoring it passed. Clientless
`wait-for` waits and locks remain unsupported.

Independent review corrected explicit shared-window and pane targets to select
the most recent containing session for session hooks. Both stock adapters now
declare every native target-read prerequisite. Native regressions failed before
the fixes, and real tmux 3.4/3.7 comparisons pass.

The compiler matrix exposed a terminal-client cancellation race: SIGTERM before
READY closed transport before server restoration could finish. Cancellation now
retains the normal EXITING/EXITED handshake. Crossing departure and suspension
messages preserve its result and single reply. Deterministic PTY/socket tests
and both-profile protocol cases failed before their fixes. Independent review
cleared the final changes.

| Gate | Result | Seconds |
|---|---|---:|
| Clang, GCC, C++26 matrix | PASS, 457 CTest entries per preset | 69.765 |
| Mid | PASS | 18.963 |
| Documentation | PASS | 156.868 |
| Analysis | PASS | 277.726 |
| Sanitizers | PASS | 79.803 |
| Fuzzing | PASS | 5.275 |
| Installed packages | PASS | 73.428 |
| Standalone source | PASS | 121.751 |

All 1,097 verification input hashes remained unchanged through the final
gates. Analysis completed all 430 units; both Doxygen warning logs are empty.
Installed Python and Node consumers and the isolated standalone source build
pass. Only this checkpoint record and the current GOAL plan changed afterward.
Evidence remains under `_build/hook-runtime/hook-operations/task-4-runtime/`;
`checks-complete/` contains the final results, and earlier failures are retained.

H4 command hooks, formats, explicit firing, observed key lists, and H5 public
diagnostics remain open. Full tmux parity is not claimed. Nothing was staged,
committed, or pushed.

## First command after-hook checkpoint

The first H4 command, `after-rename-session`, selects retained hook bodies at
initial invocation. Resumption does not select them again. Members retain
independent failure groups and share their forked hook context. Inserted work
and captured arguments remain charged to the admission through descendants,
waiting, and cancellation. Bounded diagnostics preserve primary mutation
success independently of hook failures. Direct native rename does not invent
a command after-hook.

Five native regressions cover selection, waits, failure groups, admission
failure, and captured-argument accounting. Controlled removal of hook or
argument charges made the corresponding regressions fail. Both stock 3.4 and
3.7 comparisons pass, and independent review cleared the final implementation.

| Gate | Result | Seconds |
|---|---|---:|
| Clang, GCC, C++26 matrix | PASS, 462 CTest entries per preset | 298.811 |
| Mid | PASS | 20.882 |
| Documentation | PASS | 172.279 |
| Analysis | PASS, 432 of 432 units | 299.067 |
| Sanitizers | PASS | 165.677 |
| Fuzzing | PASS | 4.907 |
| Installed packages | PASS | 76.151 |
| Standalone source | PASS | 133.446 |

An initial analysis invocation hit an additional runner timeout. Its incomplete
gate result remains recorded separately. A direct invocation completed under
the unchanged 300-second gate budget and wrote fresh completion evidence.
Analysis has little timing margin; no warning policy or budget was relaxed.
The recorded verification input hashes did not change during these gates.
Evidence is under `_build/hook-runtime/command-after-hooks/` in `checks/`,
`checks-remaining/`, and `checks-analysis-direct/`.

Subsequent binding checks confirmed complete Python parameter/return
annotations, generated native stubs, the typed-package marker, Node declarations,
and checked JavaScript JSDoc. Ruff now enforces annotation presence. Wheel
inspection explicitly rejects missing `_native.pyi` or `py.typed`; controlled
negative archives prove both checks. Valid and invalid installed Python and
Node consumers pass their respective acceptance/rejection checks. This follow-up
passed the mid gate in 17.726 seconds, installed packages in 68.936 seconds, and
documentation in 152.747 seconds. Evidence is under `_build/binding-types/`.

The prompt editor and history source headers now distinguish retained upstream
notices from C++ authorship and carry no OpenBSD source-control marker. Only
comments changed in those native files.

Window-selection measurements on both reference releases show that a no-op
can select the target session's after-hook while preserving the caller's current
execution context. Changed selection and next/previous navigation use the target
context and share `after-select-window`. Local research notes retain the pinned
sources and owned-server observations. C++ window after-hooks,
remaining H4 work, and public H5 diagnostics remain open. At that verification
point, nothing had been staged, committed, or pushed.

## Local commit and pause checkpoint

Work paused at the user's request on 2026-10-16. Local commits separate the
analysis scheduler, prompt execution, hook storage, event delivery, entity
producers, typed hook APIs, command after-hooks, terminal restoration, typing
safeguards, attribution, and documentation. Nothing was pushed. New study
captures and reports remain local and uncommitted.

The final combined implementation passed a fresh development build in 2.688
seconds, the mid checks in 19.956 seconds, and all 462 configured CTest entries
in 23.662 seconds. These are whole-command timings. The earlier full gates and
their limits are recorded above; each intermediate commit was not rebuilt.
Checkpoint evidence is retained under `_build/checkpoint-2026-10-16/`.

Resume with the remaining H4 command hooks, distinct lookup ownership and
execution context for window selection, hook formats, explicit firing, and
observed key command lists. H5 public completion and hook diagnostics remain
open. Preserve the full acceptance contract in `GOAL.md`; this checkpoint does
not establish full tmux compatibility.

## Window-selection after-hook checkpoint

Implementation resumed on 2026-10-16. `select-window`, `next-window`, and
`previous-window` declare `after-select-window` beside their typed adapters.
The immutable hook catalog coalesces identical declarations and rejects scope
conflicts. `AfterHookTargets` separates assignment lookup from the hook's
initial command context. An unchanged selection still fires the target
session's hook while retaining the caller's context, including linked windows.
Hook-local selection preserves the caller's context and suppresses recursive
automatic after-hooks; failed selection fires none.

Omitted format targets use the existing session activity model after live
command defaults and client attachment. Capture retains that fallback without
changing the admission. Activity-based ambiguous linked-identity resolution
remains outside the declared subset.

The focused native tests and real tmux 3.4/3.7 comparisons pass. Controlled
removal of the format fallback makes its regression fail; restoring it passes.
An independent review found no defects in the complete increment. All eight
configured gates passed with these whole-command timings:

| Gate | Evidence | Seconds |
|---|---|---:|
| Mid | Native, Python, Node, typing, generation, formatting, integration | 17.394 |
| Compiler matrix | Clang, GCC, and C++26; 465 CTest entries each | 215.487 |
| Documentation | Reader/internal output, callable coverage, negative probes | 139.632 |
| Analysis | 432 translation units and fatal-diagnostic negative probe | 229.607 |
| Sanitizers | Instrumented native and binding checks | 147.378 |
| Fuzzing | Protocol, terminal, and format boundaries | 4.948 |
| Packages | Installed Python and Node runtime/type consumers | 66.179 |
| Standalone | Independent source and installed native consumers | 111.548 |

Evidence is under `_build/hook-runtime/window-after-hooks/`. Product inputs
remained unchanged during verification; only local research notes changed.
The research report separates command argument formats from captured entity
facts and records pane-window field differences between the pinned sources.
Its check passed with six findings, 24 sources, and four open questions;
these additional format contracts still need owned binary probes.

H4 remains incomplete: broader command hooks, hook formats, explicit firing,
and observed key command lists are required. H5 public completion and bounded
hook diagnostics remain open. The complete implementation goal stays active.

## Hook-format checkpoint

Command-owned `CommandArgumentSyntax` declarations now parse supported flags
and positionals once. Typed requests and command hooks share immutable
`CommandArguments`; repeated flag values retain input order and use the last
value for target selection. Definition and hook retention charge the owned
parsed text.

Hook formats distinguish captured subjects from live command targets. Session,
window, and pane facts survive later mutation or deletion. Command hooks expose
normalized `hook_arguments`, positional `hook_argument_N`, and last/indexed
`hook_flag_X` values. Display, enumeration, listings, and filters share these
facts; dynamic field names are owned. Suspension and assignment replacement do
not change a selected invocation, and caller contexts do not inherit its fields.

Owned tmux 3.4/3.7 probes confirm repeated flags and suspended command facts.
Pane hooks expose captured window fields under the declared modern-behavior
adaptation because 3.4 omits them. Stock rename expands its replacement against
the target before mutation while retaining the original hook argument. Native
rename remains literal. Invalid format grammar fails before mutation.

Controlled field omissions made the focused regressions fail; restoration
passed. Independent review found no Critical or Important defect. Two minor
follow-ups remain: an explicit `FormatTargets::hook` initializer to remove a
compiler warning, and a negative registration test for reader/metadata agreement.

The hook-format and rename-expansion commits were built and tested separately.
Their full CTest runs passed 470 and 471 entries respectively. Final mid checks
passed in 18.502 seconds. Gate evidence is under
`_build/hook-runtime/hook-formats/`; all timings include startup and setup.

| Gate | Result | Seconds |
|---|---|---:|
| Mid: native, bindings, typing, generation, formatting | PASS | 18.502 |
| Compiler matrix: Clang, GCC, C++26; 471 CTest entries each | PASS | 230.771 |
| Documentation: reader/internal output and coverage probes | PASS | 168.216 |
| Analysis: 327/434 source jobs before the deadline | FAIL: timeout | 300.173 |
| Sanitizers: native and both bindings | PASS | 238.824 |
| Fuzzing: protocol, terminal, and format boundaries | PASS | 6.158 |
| Installed Python and Node consumers | PASS | 102.830 |
| Independent source build and installed C++ consumers | PASS | 161.177 |

Both analysis attempts exceeded the unchanged 300-second budget during heavy
host contention. The first scratch wrapper stopped its checker before final
validation; its separate analyzer group later finished the sources. The rerun
used the checker's deadline and stopped its owned group after 327 of 434 source
jobs. Process inspection confirmed its analyzer group had exited. Neither run
is a passed analysis gate.
The next verification step is a complete in-budget analysis run after checking
current host conditions; no checks or limits were weakened.

All code and Doxygen inputs match those used for the passing gates.
Two Markdown corrections remove stale pending-format text and a stray leading
space. This checkpoint and `GOAL.md` add status only. Study captures remain
local and uncommitted; all commits remain local.

H4 still requires broader command hooks, explicit firing, configurable key
command admissions, and suppression across resumed continuations. H5 public
completion and bounded hook diagnostics remain open. The complete application
objective remains active.

## Analysis and startup checkpoint

Analysis matches every authored source and object to its configured CMake
clang-tidy command, builds those objects without linking products, and checks
installed consumer sources. Ninja retains completed work across interruptions.
Prior completion evidence is removed before configuration; successful coverage
is published after all checks pass. Controlled regressions reject missing or
bypassed analyzer edges and stale success after a failed configure.

Check cancellation terminates the owned Linux session's process groups,
including Ninja workers in separate groups. Readiness and pidfd regressions
cover ordinary, separate-group, and SIGTERM-ignoring children. This covers the
configured pipeline; it does not promise containment of arbitrary descendants
that create new sessions.

`ServerSocketLock` releases advisory ownership before closing its descriptor.
This orders cooperative startup wakeups after unlock. The native regression
retains a duplicate descriptor while proving another opener can acquire the
lock; 25 measured simultaneous-start pairs also passed. Review accepted the
normal and error-path ownership boundaries. Forced owner death and the original
timeout's exact syscall interleaving remain unverified.

| Gate | Result | Whole-command seconds |
|---|---|---:|
| Mid: native, bindings, typing, generation, formatting | PASS | 21.02 |
| Compiler matrix: Clang, GCC, C++26; 472 CTest entries each | PASS | 216.14 |
| Documentation: reader/internal output and coverage probes | PASS | 15.45 |
| Resumed analysis: 434/434 authored sources and consumers | PASS | 243.58 |
| Cold analysis: 309/434 objects before the deadline | FAIL: timeout | 300.16 |
| Sanitizers: native and both bindings | PASS | 108.55 |
| Fuzzing: protocol, terminal, and format boundaries | PASS | 8.12 |
| Installed Python and Node consumers | PASS | 105.11 |
| Independent source build and installed C++ consumers | PASS | 163.61 |

Cold verification invalidated every authored analysis object while retaining
provisioned dependencies and configuration. Resumed analysis completed the
remaining 125 objects; its passing result does not satisfy the cold budget.
No checks, source coverage, or time limits were reduced. Inspecting Ninja's
scheduler also disproved the attempted source-size ordering, which was removed.

An earlier sanitizer run timed out the prompt suite at its five-second limit.
A verbose diagnostic run passed all 27 cases in 4.55 seconds without identifying
one stalled case; the final complete sanitizer run passed that suite in 4.64
seconds. The narrow cumulative timing margin remains a follow-up. No timeout,
assertion, or retry policy changed.

Evidence remains under `_build/analysis-investigation/`. The sequential gate
runner detected one input change: a brief-only correction in `support/check.py`.
Each gate passed, and a fresh complete mid check covered the final file. Raw
study captures remain uncommitted. Implementation commits separate the analyzer
gate repair from startup-lock ownership; all commits remain local.

The next measurement targets unnecessary complete client and pane definitions
in `Server::State`. H4 and H5 remain incomplete; this checkpoint does not claim
full tmux compatibility.

## Server-state dependency checkpoint

`Server::State` forward-declares its owned clients and panes. Construction and
destruction are defined with the complete types; direct consumers include the
entity definitions they use. State members, their order, and behavioral method
bodies are unchanged. Independent review found no remaining correctness or
dependency findings for this refactor.

Three alternating CPU-pinned pairs of `previous_window.cpp` compilation reduced
median compiler CPU time from 2.229 to 1.727 seconds and analyzer CPU time from
2.919 to 2.710 seconds. Analyzer ranges overlap and one pair regressed. These
local samples do not establish a general speedup or a passing cold-analysis
budget.

| Gate | Result | Whole-command seconds |
|---|---|---:|
| Mid: native, bindings, typing, generation, formatting | PASS | 29.64 |
| Compiler matrix: Clang, GCC, C++26; 472 CTest entries each | PASS | 276.93 |
| Documentation: reader/internal output and coverage probes | PASS | 243.31 |
| Incremental analysis: 434/434 authored sources and consumers | PASS | 67.03 |
| Cold analysis: 375/434 objects before the deadline | FAIL: timeout | 300.19 |
| Sanitizers: native and both bindings | PASS | 128.64 |
| Fuzzing: protocol, terminal, and format boundaries | PASS | 5.37 |
| Installed Python and Node consumers | PASS | 73.96 |
| Independent source build and installed C++ consumers | PASS | 122.45 |

The sequential checks verified unchanged source hashes. Cold verification
removed every authored analysis object while retaining provisioned dependencies
and configuration. After timeout, no owned checker/build workers or successful
completion report remained. The earlier cold run completed 309 objects; these
single runs cannot attribute the difference entirely to the header refactor.
No coverage, analyzer checks, or time limits changed.

Evidence remains under `_build/analysis-investigation/state-headers/`. The local
research assessment captures source comparisons, paired measurements, complete
check records, and the cold failure; its three-source verification passes.
Raw study files remain uncommitted. Only this checkpoint and `GOAL.md` status
changed after the configured gates.

The next measurement separates compiler and analyzer cost for the remaining
expensive sources. H4 command hooks and H5 public completion/diagnostics remain
unfinished, as does the complete application objective.

## Pane membership selection checkpoint

Pane target resolution observes topology before selecting its window membership.
The private selection helper preserves attached-session priority, current-link
preference, and ambiguity across containing sessions. Query order and error
propagation are unchanged; the borrowed result is consumed while the observed
memberships remain alive. Independent review found no critical or important
issue.

Three alternating pairs reduced median analyzer CPU time from 14.279633 to
4.596948 seconds. The ranges were 14.081315–14.288475 and 4.518706–4.656304.
Compiler CPU medians increased from 0.988337 to 1.046725 seconds. These local
samples do not prove a whole-gate speedup or resolve the cold-analysis failure.

| Gate | Result | Whole-command seconds |
|---|---|---:|
| Focused target, split, zoom, and hook ownership tests | PASS: 16 tests | 0.07 |
| Mid checks | PASS | 26.30 |
| Clang, GCC, C++26 matrix | PASS: 472 CTest entries each | 96.40 |
| Incremental analysis | PASS: 434/434 sources and consumers | 11.60 |
| Documentation and coverage probes | PASS | 199.38 |
| Native and binding sanitizers | PASS | 80.65 |
| Protocol, terminal, and format fuzzing | PASS | 5.18 |
| Installed Python and Node consumers | PASS | 92.17 |
| Independent source build and installed C++ consumers | PASS | 163.70 |

All eight configured gates completed sequentially with unchanged tracked
inputs. Evidence is retained under
`_build/analysis-investigation/pane-membership/`. The analysis-phase research
report passes live verification with five captured sources; raw study files
remain uncommitted.

The initial command-declaration probe replaces registration includes with
description includes in three isolated commands. All samples compile and
analyze, but compiler results are mixed and the resize analyzer cost barely
changes. Production command headers remain unchanged pending broader evidence.
The prior cold failure at 375 of 434 objects remains unresolved. H4, H5, and
the complete implementation objective remain active.

## Pane resize and command declaration checkpoint

Stock pane-resize parsing retains partial arguments in `PaneResizeArguments`
before producing a validated typed request. The command still owns iteration;
the helper owns flag consumption and final validation. Target requirements,
argument ordering, conflicting modes, default counts, and syntax errors remain
unchanged. Independent review found no issues.

Three alternating pairs reduced median analyzer CPU time from 15.210569 to
1.496908 seconds. Compiler medians changed from 1.114185 to 1.152837 seconds.
Comparison across 278,898 sequences found no request or error differences.
Changing the default count broke that comparison, and an unchecked optional
access in the helper still failed analysis. Seven existing focused tests passed.

The separate dependency change makes 31 command headers include
`CommandDescription`. Nine direct registration consumers include
`CommandRegistry`, and the prompt declaration includes its own array header.
Three alternating pairs for resize, pane selection, and session rename show
smaller compiler and analyzer medians. These measurements establish local
cost changes only. The include-only diff passed independent review.

| Gate | Result | Whole-command seconds |
|---|---|---:|
| Mid checks | PASS | 17.89 |
| Clang, GCC, C++26 matrix | PASS: 472 CTest entries each | 110.84 |
| Incremental analysis | PASS: 434/434 sources; consumer checks | 86.64 |
| Documentation and coverage probes | PASS: 2,728 callables | 147.74 |
| Native and binding sanitizers | PASS | 97.15 |
| Protocol, terminal, and format fuzzing | PASS | 4.64 |
| Installed Python and Node consumers | PASS | 66.54 |
| Independent source build and installed C++ consumers | PASS | 112.48 |
| Cold analysis after removing all audited objects | FAIL: 420/434 completed | 300.19 |
| Resumed analysis of the remaining objects | PASS: complete coverage | 50.49 |

The eight product gates ran sequentially with unchanged tracked inputs before
this checkpoint documentation. Mid checks first rejected typing errors in the
C++26 research script; its result construction now has accurate types, and its
embedded probe sources remain byte-identical. The research report passed live
verification with nine sources. Raw research remains uncommitted.

The cold run retained configured dependencies and preserved all checks and
deadlines. Its failure remains separate from resumed completion. Three pairs
for each of four sources found about 3–7 percent compiler savings without
debug data; no build configuration change was adopted. Completed cold intervals identify key-table,
command-registry, and server tests for further phase profiling. Their durations
overlap and must not be summed as elapsed or CPU time.

Evidence is retained under `_build/analysis-investigation/resize-arguments/`,
`command-description-paired/`, `command-declarations/`, and `debug-info/`.
The parser and include changes are separate local commits `73a8a9135` and
`cfb73b9a4`. Nothing was pushed. H4, H5, the cold-analysis budget, and the
complete implementation objective remain open.

## Command text parser checkpoint

`CommandTextParser` owns quotation, argument, and physical-line state for the
existing control and configuration grammars. Byte consumption has its own
function; iteration and final validation retain their separate responsibility.
The public parsing entry points, bounds, argument ownership, and error context
are unchanged. Independent review found no material defect and corrected the
field comment describing continued comments.

Three alternating pairs reduced median analyzer CPU time from 13.713764 to
3.855515 seconds. Compiler medians were 0.883486 and 0.900318 seconds, with
overlapping ranges. A state-only candidate also had overlapping analyzer
ranges; the adopted boundary separates byte consumption from iteration.

The comparison matched 188,194 input cases through single-command, command-list,
and both configuration filename modes. It compares acceptance, decoded bytes,
physical locations, and every error field. A deliberate physical-line change
broke the comparison. Unchecked optional access remained detectable; that
negative probe alone makes the diagnostic fatal. Production analyzer policy
and all nine observed warning texts remain unchanged. Seven existing focused
tests passed.

| Gate | Result | Whole-command seconds |
|---|---|---:|
| Mid checks | PASS | 18.33 |
| Clang, GCC, C++26 matrix | PASS: 472 CTest entries each | 68.29 |
| Incremental analysis | PASS: 434/434 sources; consumer checks | 6.87 |
| Documentation and coverage probes | PASS | 161.09 |
| Native and binding sanitizers | PASS | 76.26 |
| Protocol, terminal, and format fuzzing | PASS | 5.00 |
| Installed Python and Node consumers | PASS | 75.12 |
| Independent source build and installed C++ consumers | PASS | 129.01 |
| Cold analysis after removing all audited objects | FAIL: 397/434 completed | 300.22 |
| Resumed analysis and comment-only parser rebuild | PASS: complete coverage | 122.83 |

The eight product gates used unchanged tracked inputs. Subsequent source edits
correct one comment and its formatting; no runtime tokens changed. The cold
failure remains distinct from resumed completion and from the earlier failure
at 420 objects. These separate runs do not establish an aggregate timing trend.

Profiles attribute most sampled test-analysis cost to path exploration.
Three alternating pairs over ten unchanged test sources took median batch
times of 74.55 seconds with five workers and 48.97 seconds with ten. The worker
pool experiment preserves flags and checks but does not reproduce the whole
CMake gate. Keep ten workers; no test split or build configuration change was
adopted.

Evidence is retained under `_build/analysis-investigation/command-text-bytes/`,
`test-phase-costs/`, `test-function-costs/`, and `test-concurrency/`.
Raw research remains uncommitted. The cold-analysis budget, H4, H5, and the
complete implementation objective remain open.

## Rebase and direct pane lookup checkpoint

On 2026-10-20, all 141 local commits replayed unchanged onto upstream master
`e2432b7147c10db6c47be3aeb53888177c63d2dc`. The six release-3.8a fixes match
ancestor changes on that branch, excluding CVS revision identifiers.
The reference checkout, original C++ subtree, and 422 untracked research files
were preserved. The original tip remains on
`rebase-backup-707a4fbe79c44037b2118527a611bc62`. Nothing was pushed.

`WindowLayout::pane()` now searches for one leaf and returns copied geometry.
It preserves first-match traversal and missing-pane behavior. Existing geometry
assertions now verify pane identity. All nineteen layout tests pass, and a
deliberately wrong identity fails the existing singleton case. Across 33,410
matching lookups, ordinary allocations fell from 33,410 to zero. Earlier paired
analyzer ranges overlap; this change makes no analyzer timing claim.

Fresh documentation fixtures exposed an inherited `html/internal` output path
whose parent did not exist. The fixture now selects local `html` output.
Cold positive extraction and deliberately wrong parameter/reference cases pass;
production documentation navigation and warning policy are unchanged. Independent
reviews found no actionable defect in either change.

| Check | Result | Whole-command seconds |
|---|---|---:|
| Development CTest | PASS: 472 entries | 19.49 |
| GCC configure / build / CTest | PASS: 472 entries | 3.05 / 172.70 / 22.05 |
| C++26 configure / build / CTest | PASS: 472 entries | 3.28 / 153.23 / 23.10 |
| Release configure / build / CTest | PASS: 472 entries | 0.56 / 161.93 / 18.32 |
| Documentation after fixture fix | PASS | 18.68 |
| Native and binding sanitizers | PASS | 73.47 |
| Protocol, terminal, and format fuzzing | PASS | 6.38 |
| Installed Python and Node consumers | PASS | 178.69 |
| Independent source build and native consumers | PASS | 178.69 |
| Cold analysis | FAIL: 409/434 authored objects | 300.21 |
| Resumed analysis | PASS: complete coverage and consumer checks | 101.26 |
| Mid loop before fixture fix | PASS | 17.90 |
| Later mid loop | FAIL: deadline during integration | 30.10 |
| Unchanged-input mid remeasurement | PASS | 18.15 |

All configured sources and checks remain enabled, with unchanged budgets.
The failed mid run completed its recorded suites successfully but exhausted
the whole-command budget before the final Node LTS suite finished. The later
passing run does not identify the cause of that slowdown. Cold analysis remains
an open gate. Replayed history does not establish C++ protocol parity with 3.8a.

Evidence is retained under `_build/rebase-20261020/`,
`_build/analysis-investigation/pane-geometry/adoption-20261020/`, and
`_build/documentation-probe-output/`. The research record adds source S32;
raw study files remain uncommitted. The complete implementation goal remains active.

## Analysis header cache checkpoint

Commit `878848163` privately precompiles project headers for the server,
connection, and native test targets in the analysis preset. CMake's default
system-header marker suppressed first-party diagnostics; the configuration
removes it and preflight rejects its reappearance. Cache compilation retains
the analyzer configuration, lock, analyzer, and compiler dependencies.

Coverage derives cache sources from consuming compile commands and audits their
analyzer edges alongside all 434 authored sources. Controlled fixtures prove
each input change rebuilds the cache and its consumer. Missing dependencies,
suppressed header diagnostics, and a null dereference through a cached header
fail their checks. Independent review also identified an isolated-test import
dependency; explicit path setup fixes it, and the test passes alone.

The isolated complete-object comparison takes 323.87 seconds without the
caches and 257.66 with them, including three cold cache compilations. Compiler
settings match apart from cache arguments, and both report the same 829 distinct
first-party diagnostics. The production cold gate subsequently times out once;
its compile and analyzer commands match the candidate after path normalization.
The fresh cold run passes, with all 437 outputs removed before starting.

| Check | Result | Whole-command seconds |
|---|---|---:|
| Focused gate tests | PASS: 10 tests | 0.55 |
| Development CTest | PASS: 472 entries | 19.98 |
| Mid: native, bindings, typing, generation, formatting | PASS | 18.45 |
| Documentation and coverage probes | PASS | 11.86 |
| First cold analysis | FAIL: 426/437 objects | 300.27 |
| Resumed analysis and consumer checks | PASS: complete coverage | 75.55 |
| Fresh cold analysis and consumer checks | PASS: 434 sources and 3 caches | 278.16 |
| Native and binding sanitizers | PASS | 70.68 |
| Protocol, terminal, and format fuzzing | PASS | 4.91 |
| Installed Python and Node consumers | PASS | 73.93 |
| Independent source build and installed C++ consumers | PASS | 118.30 |

All seven passing configured gates use the same tracked contents, unchanged
during each command. Development and sanitizer regeneration requires no
compilation, and the final analysis dry run requires no object work. The cold
pass includes configuration, cache creation, all expected source objects,
consumer analysis, and the fatal probe. It records 2610.63 child CPU seconds.
The preceding timeout remains separate; stable timing headroom is not promised.

Evidence is retained under `_build/analysis-investigation/pch-adoption-20261020/`.
Research sources S42–S45 preserve the measurements and limits; raw study files
remain uncommitted. H4, H5, and the complete tmux implementation remain open.

## Latest upstream rebase checkpoint

All 146 commits replayed unchanged onto upstream master
`6f655f487338c0a49a3ec2052e559f73f4419c8a`. The six 3.8a release fixes are
present in its history. No paths overlapped, no conflicts required resolution,
and the C++ subtree stayed identical. The original tip remains on
`rebase-backup-5b1571c263ce43f995c32e1da523a510`; the reference checkout and
untracked studies were preserved. Nothing was pushed. This source rebase does
not establish C++ protocol compatibility with 3.8a.

| Check | Result | Whole-command seconds |
|---|---|---:|
| Development build / CTest | PASS: 472 entries | 185.57 / 30.32 |
| Mid: native, bindings, typing, generation, formatting | PASS | 25.46 |
| Documentation | PASS | 17.67 |
| Cold analysis | FAIL: deadline at 409/437 outputs | 300.31 |
| Resumed analysis and consumers | PASS: complete coverage | 80.72 |
| Native and binding sanitizers | PASS | 230.10 |
| Protocol, terminal, and format fuzzing | PASS | 5.13 |
| Installed Python and Node consumers | PASS | 125.92 |
| Independent source build and installed C++ consumers | PASS | 136.95 |

The failed cold run has no process CPU or host-pressure record, so its slower
completion cannot be attributed to the rebase. Completed Ninja intervals
overlap and do not substitute for whole-command or CPU timings. Evidence is
retained under `_build/rebase-latest-20261020/`.

An isolated LLVM frontend adapter preserves diagnostic policy in controlled
probes, but its sampled gains do not establish complete coverage or a faster
gate. It remains a measurement tool. Function-level timing locates expensive
optional analysis in `run_server` and one control-client lifecycle test.
Moving the complete poll snapshot into a local owner increases median daemon
analysis CPU time from 17.33 to 19.58 seconds across three alternating pairs;
the candidate is rejected. Research sources S46–S50 retain the measurements,
code, and limitations outside committed history. No analyzer policy, test,
runtime source, worker count, or budget changed. H4 and H5 remain unfinished.

## Control departure analysis checkpoint

Commit `7e215685c` names the existing four control-client departure cases by
framing and attachment state. The assertions and scenarios remain unchanged.
Three alternating comparisons reduce combined compiler/analyzer CPU median
from 36.46 to 25.82 seconds with the same 50 distinct diagnostics. All four
cases reject an inverted departure assertion; controlled optional-access and
fatal path defects remain detectable inside parameterized bodies.

Commit `e36cd159b` includes ordinary, fixture, and parameterized test bodies in
the callable inventory and Doxygen extraction. Positive and missing-brief
probes cover all three forms. The naming callback has its own documented
function, outside macro registration scaffolding.

Commit `d5d3b69e5` restores the locked legacy fixture from a dated Ubuntu
snapshot after its archive disappeared from the live mirror. Package version,
archive hash, and executable hash remain unchanged. Bootstrap restores the
removed local environment and build tools.

| Check | Result | Whole-command seconds |
|---|---|---:|
| Recovery cold analysis | FAIL: deadline at 431/437 outputs | 300.22 |
| Resumed recovery analysis | PASS: complete coverage | 55.04 |
| Development CTest | PASS: 475 entries | 26.24 |
| Mid: native, bindings, typing, generation, formatting | PASS | 18.83 |
| Cold documentation inventory and coverage probes | PASS | 160.46 |
| Cold analysis and consumers | PASS: 434 sources and 3 caches | 281.98 |
| Native and binding sanitizers | PASS | 279.45 |
| Protocol, terminal, and format fuzzing | PASS | 5.33 |
| Installed Python and Node consumers | PASS | 138.79 |
| Independent source build and installed C++ consumers | PASS | 216.52 |

All eight passing gates used unchanged inputs matching the committed test and
documentation changes. The sanitizer build first needed its documented
configure step. The complete cold pass rebuilt every authored object and
header cache; its 18-second margin does not establish dependable timing.
Paired measurements support local savings, but changing host conditions
prevent attributing the full-gate difference to this test change alone.
Earlier failures remain recorded. Alternate compiler presets were not rerun
for this test and documentation increment.

Evidence is retained under `_build/recovery-20261029/` and
`_build/analysis-investigation/control-case-20261029/`. Research sources
S51–S55 preserve the comparisons and limits; raw studies remain uncommitted.
Nothing was pushed. Continue the remaining command hooks, explicit firing,
key-command admissions, and public hook diagnostics under H4/H5. The full
implementation objective remains active.

## Explicit hook firing checkpoint

Commit `69f9129f1` implements `set-hook -R` through retained hook definitions and
the existing bounded command queue. Firing expands the complete name before
lookup, ignores assignment flags and body text, and treats unknown or indexed
names as no-ops. Nested members retain their own context through waits and
replacement without changing the caller's context.

Name expansion preserves partial target ancestors and attached-client defaults;
execution fallback remains separate. Shared `AttachedClientSelection` supports
ordinary and control clients, while prompts retain their terminal requirement.
Environment and TTY-based client inference remain unsupported. Independent
review identified and verified the correction to partial-target format facts.

Hook flag parsing now records presence before constructing the selected action.
Three alternating comparisons reduce compiler/analyzer CPU median from 14.92
to 1.02 seconds with the same 23 distinct diagnostics. A differential comparison
preserves every result and error across 408,410 argument sequences. A deliberate
lost firing flag fails that comparison. These measurements establish a local
improvement, not a whole-gate speedup.

| Check | Result | Whole-command seconds |
|---|---|---:|
| Focused stock comparisons | PASS: 10 cases against tmux 3.4/3.7 | 0.82 |
| Focused native tests | PASS: 49 tests | 0.11 |
| Development CTest | PASS: 475 entries | 22.34 |
| Mid: native, bindings, typing, generation, formatting | PASS | 20.39 |
| Documentation and coverage probes | PASS | 174.72 |
| Reviewed candidate cold analysis | FAIL: deadline at 435/438 outputs | 300.21 |
| Revised parser cold analysis | FAIL: deadline at 425/438 outputs | 300.23 |
| Isolated revised cold analysis | FAIL: deadline at 436/438 outputs | 300.12 |
| Isolated analysis continuation and consumers | PASS: all 435 sources | 38.99 |
| Native and binding sanitizers | PASS | 167.48 |
| Protocol, terminal, and format fuzzing | PASS | 5.33 |
| Installed Python and Node consumers | PASS | 77.10 |
| Independent Clang source build and installed C++ consumers | PASS | 134.50 |
| Cold GCC and C++26 compiler matrix | FAIL: deadline during C++26 build | 305.00 |
| C++26 build and CTest continuation | PASS: 475 entries | 76.45 |

The cold compiler matrix completes GCC configuration, compilation, and all 475
CTest entries before its timeout during the C++26 build. The continuation
completes that build and all 475 entries. This establishes compiler coverage,
while the complete cold matrix still exceeds its 300-second budget.

The revised-parser checks use unchanged tracked inputs. The first cold-analysis
failure predates that parser refinement; its continuation also completes. The
isolated cold run leaves two test translation units unfinished, and its
continuation restores complete analysis coverage. No source, diagnostic policy,
worker count, or budget was removed or weakened. Timing across these runs does
not establish a contention cause or dependable cold-build margin.

Evidence is retained under `_build/recovery-20261029/`,
`_build/review-explicit-hook/`, and
`_build/analysis-investigation/hook-arguments-20261029/`. Research sources
S56–S57 retain the parser comparison and product checks; the later compiler
receipts remain separate. Raw studies remain uncommitted and nothing was pushed.
Remaining command hooks, key-command admissions, and public hook diagnostics
keep H4/H5 open. Resolve structural verification costs before adding tests.

## Terminal test domain checkpoint

Commit `dab507bb9` separates the existing `TerminalState` and `TerminalHistory`
suites into domain-specific source files. All 23 test bodies, briefs, names,
assertions, and the history helper remain unchanged. Both files use the same
native test target and analysis policy. Independent review confirms discovery,
source coverage, and the preserved test contents.

The original terminal test edge takes 38.21 seconds in an isolated sample.
A separate profile records 35.04 seconds in path-analysis callbacks across its bodies.
Three alternating comparisons measure combined compiler/analyzer CPU medians
of 37.21 seconds before and 36.86 after the split. Their ranges overlap, so
these measurements establish no aggregate CPU improvement. The smaller units
give the build scheduler separate work without adding test scenarios. Both
deliberate assertion defects fail, and all three comparisons preserve the same
20 distinct diagnostics.

| Check | Result | Whole-command seconds |
|---|---|---:|
| Development build / focused terminal tests | PASS: 23 cases | 2.38 / 0.01 |
| Development CTest | PASS: 475 entries | 22.32 |
| Mid: native, bindings, typing, generation, formatting | PASS | 22.73 |
| Documentation and coverage probes | PASS | 166.70 |
| Cold analysis and installed consumers | PASS | 292.63 |
| Native and binding sanitizers | PASS | 80.74 |
| Protocol, terminal, and format fuzzing | PASS | 5.49 |
| Installed Python and Node consumers | PASS | 81.54 |
| Independent source build and installed C++ consumers | PASS | 146.69 |
| Incremental GCC and C++26 checks | PASS: 475 entries each | 60.25 |

All eleven passing receipts preserve unchanged tracked inputs matching the
test split. The cold gate starts with all 436 authored objects and three
header-cache outputs absent, then completes every required output. Its full
diagnostic union preserves all 869 distinct findings from the preceding run
and continuation. It retains the fatal-analysis probe and installed consumers.

The 7.37-second cold margin does not establish dependable headroom or a causal
whole-gate speedup. Earlier cold-analysis failures remain recorded. Alternate
compiler checks use existing builds and do not qualify the earlier cold
compiler-matrix timeout.

Evidence is retained under `_build/recovery-20261029/`,
`_build/analysis-investigation/tail-cost-20261029/`, and
`_build/analysis-investigation/terminal-test-boundary-20261029/`. Research
sources S58–S59 retain the profiles, comparisons, review, and product receipts.
Raw studies remain uncommitted and nothing was pushed. H4, H5, and the full
implementation objective remain open.

## Window rename after-hook checkpoint

Commit `0f99620a5` declares `after-rename-window` beside `RenameWindowCommand`.
Shared argument parsing retains repeated target flags and original replacement
expressions. The adapter resolves an exact membership, expands supported
formats before the native mutation, and supplies that membership for hook
lookup and execution. Session selection and the caller's context remain intact.
No command-specific branch was added to dispatch, transport, or the event loop.

The focused native regression failed while the hook was unsupported and passes
with the implementation. Owned tmux 3.4/3.7 comparisons cover a noncurrent
window shared by two sessions, target-owned assignments, original hook
arguments, shared naming, caller continuity, missing-target failure, and native
mutation without stock command hooks. The existing malformed-format rejection
case checks that failure preserves the name and revision. Independent review
found no actionable issues in the adapter, tests, or tracked documentation.

| Check | Result | Whole-command seconds |
|---|---|---:|
| Mid: native, bindings, typing, generation, formatting | PASS | 24.35 |
| Development CTest | PASS: 476 entries | 23.55 |
| Dependency-current analysis and installed consumers | PASS | 20.42 |
| Documentation and coverage probes | PASS | 166.17 |
| Native and binding sanitizers | PASS | 78.48 |
| Protocol, terminal, and format fuzzing | PASS | 5.08 |
| Installed Python and Node consumers | PASS | 77.83 |
| Independent source build and installed C++ consumers | PASS | 162.64 |
| Incremental GCC and C++26 checks | PASS: 476 entries each | 64.11 |

All nine configured gate receipts preserve unchanged tracked inputs matching
the archived implementation. Analysis covers 436 authored sources and three
header-cache outputs through dependency-current CMake work. These analysis
and alternate-compiler runs reuse existing builds; they do not establish new
cold timing or resolve the earlier cold-budget failures.

Research sources S35–S38 retain the reference probe, pinned command sources,
review, patch, and verification receipts. Raw studies remain uncommitted.
Nothing was pushed. Exact session:index targets and the existing bounded name
and format contracts remain the supported subset. Wider after-hooks,
configurable key admissions, resumed hook suppression, binding diagnostics,
H4/H5 completion, and the full multiplexer objective remain open.

## Window key command checkpoint

Commit `8d687ff11` queues default next/previous and digit selections through
their registered command adapters. `ClientKeyInput` retains suffix bytes until
the observed command root and inserted hooks finish. Prompt editing shares
that ownership boundary. Admission backpressure preserves an unaccepted key;
accepted work consumes it once, including when execution later fails.

Navigation retains its targetless arguments, and digit bindings supply
`-t :=N`. The shared session resolver handles omitted command targets, while
selection accepts exact current-session indices. Failed indices and
single-window navigation produce bounded client errors. Native navigation
keeps its existing no-op behavior for one membership.

The original regression failed because direct key dispatch bypassed the queue.
Named next/previous/digit cases now preserve hook arguments and retain a split
suffix through a waiting hook. Real C++ and stock tmux 3.4/3.7 clients prove
program-input ordering, independent client progress, and terminal restoration.
Owned stock-server probes agree with paste detection disabled. Additional
tests cover stale defaults, attachment/activity fallback, absent clients, and
malformed indices. Independent review approved the implementation and tests.

| Check | Result | Whole-command seconds |
|---|---|---:|
| Mid: native, bindings, typing, generation, formatting | PASS | 20.81 |
| Development CTest | PASS: 480 entries | 22.48 |
| Affected analysis rebuild and installed consumers | PASS | 294.31 |
| Documentation and coverage probes | PASS | 218.69 |
| Native and binding sanitizers | PASS | 191.59 |
| Protocol, terminal, and format fuzzing | PASS | 5.76 |
| Installed Python and Node consumers | PASS | 80.00 |
| Independent source build and installed C++ consumers | PASS | 156.32 |
| GCC and C++26 checks | PASS: 480 entries each | 267.91 |

The first affected analysis rebuild exceeded 300 seconds at 313 of 314
outputs. Replacing the new test's loop with three named parameter cases
preserved every scenario and assertion. One isolated comparison reduced
analyzer CPU time from 52.26 to 31.99 seconds. The passing aggregate run
invalidated and rebuilt the same 314 outputs, retained all checks, and verified
coverage of all 436 authored sources and three header caches. Its 5.69-second
margin remains fragile; this is neither a full cold run nor dependable timing
headroom. The earlier failure remains recorded.

An early shared-header development build also exceeded its requested
30-second budget and reached its 60-second watchdog. Continued development
builds completed within the outer budget; the failed receipt is retained.

All nine final gate receipts preserve unchanged tracked inputs matching the
archived implementation. Research sources S39–S44 retain the reference probe,
pinned key/input sources, review, patch, timing comparisons, and verification.
Raw studies remain uncommitted and nothing was pushed. Runtime configurable
key tables, replacement/removal semantics, ordering behind earlier startup
commands, wider after-hooks, resumed hook suppression, public diagnostics,
H4/H5 completion, and the full multiplexer objective remain open.

## Runtime key design checkpoint

Runtime key-table implementation remains pending. Sixteen owned reference
scenarios on tmux 3.4 and 3.7 establish the next ownership and ordering contract.
They cover atomic assignment, pending replacement/removal, client-retained
tables after name reuse, startup FIFO ordering, both copy-mode tables, and
root removal. Terminal cases restore their clients normally. Debug-log events
prove the startup keys entered the blocked queue before its wait was released.

The planned model separates `DefaultKeyBindingCatalog`, live `KeyTable`
objects, `ServerKeyTables` name lookup, and client-held table identity. Key
callbacks resolve bindings at their FIFO position and insert retained command
definitions before later work. Registered operations supply stock commands and
typed Python/Node interfaces. The implementation sequence is in `GOAL.md`.

Independent design review identified incorrect root-removal ordering in the
draft. The corrected contract removes name lookup before clients resolve their
fallback. Two additional reference cases prove that deleted root bindings stay
inactive and existing clients observe the replacement root. The reviewer found
no remaining material planning questions.

The comparison also records release differences in note-only updates and
listing presentation. Quiet unbinding can return process status zero while
discarding its group's remaining commands. Initial probe assumptions about
exit status and singleton stdout are retained separately from the successful
bulk-listing observations. These are reference findings, not C++ feature tests.

Research sources S45–S54 retain source pins, binary hashes, probe source, and
observations. Raw studies remain uncommitted. Production code and the previous
implementation qualification are unchanged; this checkpoint adds a source-backed
design contract without claiming runtime key-table support or full tmux parity.

## Ordered callback prerequisite and terminal bounds

`CommandQueue::enqueue_callback` admits bounded, move-owned work at the FIFO
tail. It shares command insertion, suspension, and cancellation ownership,
without acquiring a stock command name or automatic after-hook. Observed
completion includes inserted descendants. An ungrouped failure retires only
that item, preserving independent later callbacks. Tests prove execution-time
lookup, waiting children, lifetime release, exception isolation, and atomic
capacity rejection. A controlled negative proves failure-group isolation.
Independent review found no required changes to this increment.

Fuzzing found a separate libvterm crash: a repeated wide glyph could start in
the final column and write a nonexistent continuation cell. A C++ extent
predicate now bounds both REP emission and screen glyph mutation before any
cell changes. Sanitizer regressions cover partial and exact-fit repetition,
one-column screens, and combining after shrink; the minimized input remains
in the fuzz corpus. Generated external source hashes remain locked. Repetition
fidelity and already-clipped resize cells remain separate limitations.

The helper rebuild also exposed a missing archive dependency. Explicit object
prerequisites now refresh the static archive when a C++ helper changes.
The negative receipt retains differing compiled-object and archive-member
hashes; after repair they match, and an unchanged build performs no work.
Independent review approved the bounds and dependency corrections.

| Check | Result | Whole-command seconds |
|---|---|---:|
| Mid: native, bindings, typing, generation, formatting | PASS | 18.73 |
| Development CTest | PASS: 487 entries | 21.33 |
| Dependency-current analysis and installed consumers | PASS | 3.23 |
| Documentation and coverage probes | PASS | 154.50 |
| Native and binding sanitizers | PASS | 80.84 |
| Protocol, terminal, and format fuzzing | PASS | 4.83 |
| Installed Python and Node consumers | PASS | 73.84 |
| Independent source build and installed C++ consumers | PASS | 121.78 |
| GCC and C++26 checks | PASS: 487 entries each | 147.34 |

The preceding full analysis rebuild covered 437 authored sources and three
header caches in 298.81 seconds. The archive dependency changed during that
run; the subsequent 3.23-second check verifies stable final inputs. The full
rebuild's 1.19-second margin does not establish reliable cold-budget headroom.
Earlier failures and the unchanged five-minute budget remain recorded.

Terminal key FIFO integration, default command definitions, mutable table
ownership, stock adapters, typed binding operations, wider hooks, and the
complete application goal remain open. Raw studies remain uncommitted.

## Ordered terminal key checkpoint

Terminal keys now join the invoking client's FIFO before table or target lookup.
Earlier commands and their descendants finish first; key command bodies insert
before later admissions. Callbacks retain client and key identities, while the
client owns the decoded records and raw bytes. Prompt editing can consume those
bytes during a waiting root, including one in another queue. Ordinary suffix
input retains that root's completion boundary.

Admission is bounded to 64 decoded keys per readiness turn and 64 KiB of raw
input, including queued keys. ASCII batching cannot cross admission bursts.
Rejected admission wakes when capacity returns; a full queue rejects an
executing key's command body without waiting on itself. PTY pressure suspends
whole keys while other clients progress. Departure discards input without
reusing identities retained by old callbacks.

The original regression split the old window before an earlier waiting
selection completed. It now splits the selected window before later commands.
Review also exposed a prompt readiness spin, proved by a failing regression;
consuming prompt input now retires that readiness. Existing tmux 3.4 and 3.7
tests caught an error overlay obscuring later pane output. Message dismissal
now follows command-root completion, with the existing test deadlines retained.
Independent review has no remaining blocking findings for this increment.

| Check | Result | Whole-command seconds |
|---|---|---:|
| Mid: native, bindings, typing, generation, formatting | PASS | 20.69 |
| Development CTest | PASS: 494 entries | 24.35 |
| Dependency-current analysis and installed consumers | PASS | 147.80 |
| Documentation and coverage probes | PASS | 163.69 |
| Native and binding sanitizers | PASS | 152.04 |
| Protocol, terminal, and format fuzzing | PASS | 5.36 |
| Installed Python and Node consumers | PASS | 72.24 |
| Independent source build and installed C++ consumers | PASS | 139.69 |
| GCC and C++26 checks | PASS: 494 entries each | 205.30 |

Analysis covers 439 authored sources and three header caches. This incremental
run does not establish dependable cold-budget headroom; earlier failures and
the unchanged five-minute budget remain recorded. Two misplaced lambda briefs
failed documentation coverage before correction; no coverage rule was relaxed.

Default command definitions, mutable key tables, startup binding replacement,
stock adapters, typed inspection, wider hooks, and the complete application
objective remain open. Raw studies remain uncommitted; nothing was pushed.

## Omitted pane target checkpoint

`split-window` and `select-pane` now resolve omitted targets when they execute.
They preserve a live queued target's exact window membership and pane, including
an inactive pane in another linked session. Invalid defaults fall back to the
invoking client's attachment, then session activity. A stale client fails before
either lookup. Explicit pane membership rules and mandatory native identities
remain unchanged; no synthetic `-t` argument enters the command definition.

Native regressions cover retained definitions, membership removal, changed
attachment, session activity, and stale clients. Real tmux 3.4 and 3.7 reference
tests suspend a command group, change its active pane from another client, then
verify selection and splitting retain the queued membership and pane. Three
native cases failed before implementation. An obsolete zoom rejection failed
the first mid check; it now verifies supported omitted selection while retaining
missing-value rejection. Independent review found no remaining issues in this
prerequisite, committed as `f2941bf0a`.

| Check | Result | Whole-command seconds |
|---|---|---:|
| Mid: native, bindings, typing, generation, formatting | PASS | 20.71 |
| Development CTest | PASS: 498 entries | 21.72 |
| Dependency-current analysis and installed consumers | PASS | 33.99 |
| Documentation and coverage probes | PASS | 242.74 |
| Native and binding sanitizers | PASS | 87.93 |
| Protocol, terminal, and format fuzzing | PASS | 5.29 |
| Installed Python and Node consumers | PASS | 131.93 |
| Independent source build and installed C++ consumers | PASS | 188.51 |
| GCC and C++26 checks | PASS: 498 entries each | 68.92 |

Analysis covers 439 authored sources and three header caches. This incremental
run does not establish reliable cold-budget headroom. An unchanged development
build performs no work. The existing budgets and earlier failure records remain.

Relative pane selection, remaining default-command prerequisites, retained key
definitions, mutable tables, typed table operations, wider hooks, and the full
application objective remain open. Raw studies remain uncommitted; nothing was
pushed.

## Copy command target checkpoint

2026-10-29: `copy-mode` and `send-keys -X` resolve omitted pane targets at
execution through the shared pane resolver. `CopyModeAction` retains a validated
factory and repeat count independently of that target. Repeated admissions
create fresh native requests without reparsing action names or changing caller
context and shared pane selection. The change is committed as `cff808a1c`.

Three native regressions failed before implementation: definition reuse with
omitted targets, stale-client rejection for explicit targets, and missing
startup query dependencies. Real tmux 3.4 and 3.7 comparisons verify the retained
pane across a wait and another client's selection change. Existing stock-copy
tests also exercise omitted targets. Independent review found no blocking
issues. Its minor coverage limitation remains: the startup regression removes
several query dependencies together, rather than each one separately.

| Check | Result | Whole-command seconds |
|---|---|---:|
| Mid: native, bindings, typing, generation, formatting | PASS | 20.76 |
| Development CTest | PASS: 501 entries | 22.57 |
| Dependency-current analysis and installed consumers | PASS | 44.98 |
| Documentation and coverage probes | PASS | 190.83 |
| Native and binding sanitizers | PASS | 101.90 |
| Protocol, terminal, and format fuzzing | PASS | 5.75 |
| Installed Python and Node consumers | PASS | 91.94 |
| Independent source build and installed C++ consumers | PASS | 174.45 |
| GCC and C++26 checks | PASS: 501 entries each | 49.16 |

The first compiler matrix completed both suites after its timing monitor
disappeared; its log remains separate from the final measured run. Analysis
covers 439 authored sources and three header caches. This incremental result
does not establish dependable cold-budget headroom. An unchanged development
build performs no work.

Remaining default commands, prefix/paste backpressure, retained key definitions,
mutable tables, typed table operations, wider hooks, and the complete application
objective remain open. Raw studies remain uncommitted; nothing was pushed.

## Resize and layout target checkpoint

2026-10-29: `resize-pane`, `next-layout`, `previous-layout`, and `select-layout`
resolve omitted targets at execution through shared command-default lookup.
Requests retain resize adjustments or layout choices separately from targets.
Live queued membership and pane take precedence over attachment and session
activity. A retired pane invalidates the queued default even when its window
survives. Fallback preserves caller context; native operations still receive
concrete identities. The change is committed as `f20a9dfd2`. Two unrelated
compiler-warning corrections are separate in `d97e773b2`.

Seven focused cases failed before implementation. Reused definitions preserve
exact linked memberships and inactive pane targets; dependency tests remove
each required operation individually and prove a complete catalog succeeds.
Real tmux 3.4 and 3.7 comparisons cover resizing, zoom, and layout changes after
another client changes shared selection while the command waits. Independent source
review found no actionable defects. Initial checks also caught two obsolete
rejection expectations and an overlong Python brief; their failed receipts
remain separate from the passing results.

| Check | Result | Whole-command seconds |
|---|---|---:|
| Mid: native, bindings, typing, generation, formatting | PASS | 21.75 |
| Development CTest | PASS: 505 entries | 28.38 |
| Dependency-current analysis and installed consumers | PASS | 246.92 |
| Documentation and coverage probes | PASS | 194.63 |
| Native and binding sanitizers | PASS: 505 entries | 210.17 |
| Protocol, terminal, and format fuzzing | PASS | 5.08 |
| Installed Python and Node consumers | PASS | 83.28 |
| Independent source build and installed C++ consumers | PASS | 237.24 |
| GCC and C++26 checks | PASS: 505 entries each | 274.08 |

Analysis covers 439 authored sources and three header caches. This incremental
result does not establish dependable cold-budget headroom. An unchanged
development build performs no work. Every gate retains its existing budget.

Relative pane selection, paste/prefix continuation ownership, `detach-client`,
canonical default definitions, mutable key tables, wider hooks, and the full
application objective remain open. Raw studies remain uncommitted; nothing was
pushed.

## Relative pane target checkpoint

2026-10-29: `split-window`, `select-pane`, `resize-pane`, `copy-mode`, and
`send-keys -X` retain typed exact identities or relative pane offsets. `:.+[N]`
and `:.-[N]` wrap through logical pane order from the resolved window's live
active pane. Queued membership remains exact, including shared windows linked
twice into a session. A retired queued pane invalidates the whole default before
fallback. Native operations still receive concrete identities. The change is
committed as `31e415791`.

Focused failures established the missing behavior before implementation.
Regressions cover definition reuse, non-numeric pane order, wrapping, large
counts, unchanged selection, zoom, stale clients, and retired-pane fallback.
Real tmux 3.4/3.7 comparisons retain a linked target across a wait while another
client changes selection. Malformed, zero, and oversized offsets reject before
effects; the pinned older releases can treat those inputs as no-ops.
Independent review found no actionable defects.

| Check | Result | Whole-command seconds |
|---|---|---:|
| Mid: native, bindings, typing, generation, formatting | PASS | 20.15 |
| Development CTest | PASS: 508 entries | 27.41 |
| Dependency-current analysis and installed consumers | PASS | 98.34 |
| Cold documentation inventory and coverage probes | PASS | 239.03 |
| Native and binding sanitizers, with diagnostic output | PASS: 508 entries | 85.78 |
| Protocol, terminal, and format fuzzing | PASS | 5.77 |
| Installed Python and Node consumers | PASS | 84.67 |
| Independent source build and installed C++ consumers | PASS | 134.92 |
| GCC and C++26 checks | PASS: 508 entries each | 71.47 |

Documentation traversal now checks token presence without copying every token,
and skips that unused inspection for lambdas. This separate change is
`457eac8eb`. All 2,802 callable records match the preceding complete inventory
byte for byte; controlled positive and negative probes pass. Independent review
found no semantic or token-lifetime defects. Three paired local measurements
had mixed timing results, so they do not establish a reliable speedup.

The earlier cold documentation gate exceeded 300 seconds after finishing its
inventory, leaving insufficient time for the probes. Resumed verification
passed before the traversal change. Both records remain separate from the
subsequent cold pass. Analysis covers 439 authored sources and three header
caches; its incremental result does not establish dependable cold headroom.

Timing variability remains unresolved. An earlier mid gate exceeded 30 seconds;
phase instrumentation passed in 27.32 seconds before the final canonical pass.
Two sanitizer gates exceeded individual suite deadlines: six suites initially,
then the hook-reference suite alone. Targeted diagnostics passed, followed by
the full pass with verbose pytest timing output. The 22-case hook-reference
suite took 4.42 seconds against its unchanged five-second deadline. No cause
for the earlier overruns was established, and no assertions, cases, or deadlines
were relaxed. Failed receipts remain preserved.

An unchanged development build performs no work. Paste/prefix continuation
ownership, `detach-client`, canonical default definitions, mutable key tables,
wider hooks, and the complete application objective remain unfinished. Address
the recurring sanitizer timing margin before expanding tests. Raw studies
remain uncommitted; nothing was pushed.

## Sanitizer build checkpoint

2026-10-29: sanitizer targets now compile at `-O1`, including nanobind's runtime
and libvterm. Debug symbols, assertions, frame pointers, fatal ASan/UBSan
settings, and fuzz instrumentation flags remain enabled. The sanitizer build
preset uses five compiler workers; test scheduling and deadlines are unchanged.
The change is committed as `c9a02d913` and follows
[LLVM's ASan guidance](https://clang.llvm.org/docs/AddressSanitizer.html#usage).

Unoptimized hook-reference runs repeatedly exceeded their five-second deadline.
With an isolated optimized daemon and the original report implementation,
three complete runs passed in 2.41–2.91 seconds. Report-lookup experiments added
no clear benefit under those settings, so application source was restored
unchanged. The final configured hook-reference suite passes in 2.38 seconds.

The complete rebuild removed all 453 instrumented C++ objects and nine libvterm
objects first. Compilation took 221.42 seconds; all 508 CTest entries then
passed in 47.25 seconds. Deliberate memory, signed-overflow, and leak failures
were detected. Independent review checked the final settings, scope, and
verification records without finding actionable defects.

| Check | Result | Whole-command seconds |
|---|---|---:|
| Development build and mid checks | PASS | 22.59 |
| Development CTest | PASS: 508 entries | 23.65 |
| Dependency-current analysis and installed consumers | PASS | 7.44 |
| Complete documentation inventory and coverage probes | PASS | 164.03 |
| Instrumented rebuild, tests, and fault probes | PASS: 508 entries | 269.28 |
| Protocol, terminal, and format fuzzing | PASS | 1.56 |
| Installed Python and Node consumers | PASS | 78.14 |
| Independent source build and installed C++ consumers | PASS | 135.27 |
| GCC and C++26 checks | PASS: 508 entries each | 59.99 |

The earlier four-worker rebuild exhausted the unchanged 300-second gate during
CTest entry 499. Its failure remains separate from the five-worker pass.
Earlier unoptimized suite timeouts and discarded experiments remain recorded;
their passing checks are not evidence for the final change. Analysis covers
439 authored sources and three header caches incrementally; dependable cold
headroom remains unproven.

Paste/prefix continuation ownership, `detach-client`, canonical default
definitions, mutable key tables, wider hooks, and the full application objective
remain unfinished. Central and command-owned support notes also contain stale
hook restrictions that need reconciliation with registered behavior. Raw studies
remain uncommitted; nothing was pushed.

## Paste command target checkpoint

2026-10-29: `paste-buffer` and `pasteb` now accept omitted pane targets and
`:.+[N]`/`:.-[N]` offsets through the shared pane resolver. Reusable definitions
retain buffer selection independently of the target resolved at execution.
Pasting preserves the caller's queued membership and shared selection; native
operations still receive concrete pane identities. Backpressure still rejects
the entire paste before admitting its bytes.

The new native regression first failed because the adapter required `-t`.
It now covers an inactive queued pane in a linked window, changed active-pane
selection after preparation, preserved context, and stale-client rejection.
Real tmux 3.4 and 3.7 clients exercise omitted default paste against the C++
server. The existing registry fixture now declares the resolver's four query
prerequisites; its assertions remain intact.

Hook assignment and firing support now comes from command descriptions.
Central policy no longer maintains a second hook-name list or incorrectly
describes explicit firing as unsupported. Hook quirks remain protocol policy;
supported names remain discoverable through the hook catalog and inspection
operations.

The development test preset uses two CTest workers. The existing fixtures own
separate processes, temporary directories, and sockets. This restores mid-loop
margin after serial execution exceeded 30 seconds under contention. The
scheduling change preserves test selection, assertions, labels, and deadlines.

| Change | Commit |
|---|---|
| Command-owned hook support notes | `dcb9d036b` |
| Two development test workers | `4066b4d4e` |
| Execution-time paste targets | `1eadc828e` |

All nine verification commands below passed on identical tracked inputs.
Independent reviews approved the three scopes after correcting the registry
fixture and stale introductory documentation.

| Check | Result | Whole-command seconds |
|---|---|---:|
| Native/language/type/format/generation mid loop | PASS | 13.16 |
| Development CTest | PASS: 509 entries | 14.01 |
| Incremental analysis, including consumer examples | PASS | 35.97 |
| Documentation inventory and controlled failures | PASS | 214.15 |
| Sanitizer build, CTest, and fault probes | PASS: 509 entries | 57.39 |
| Protocol, terminal, and format fuzzing | PASS | 1.74 |
| Installed Python and Node consumers | PASS | 153.37 |
| Independent source build and installed C++ consumer | PASS | 180.32 |
| GCC and C++26 configure/build/test | PASS: 509 entries each | 79.07 |

The first sanitizer run timed out in the 22-case hook-reference suite at
5.06 seconds. An instrumented per-case diagnostic then passed all 22 cases in
2.48 seconds; its slowest case took 0.27 seconds. The full passing sanitizer
run enabled verbose per-case diagnostics and unbuffered output, with the same
tests and deadlines. The earlier failure remains an unresolved timing concern.
Serial mid failures and the initial target/registry failures remain
in the local verification records. Analysis covered all 439 authored sources
and three header caches incrementally; cold-analysis margin remains unproven.

Bounded paste and prefix continuations, `detach-client`, canonical default
definitions, mutable key tables, wider after-hooks, and public hook diagnostics
remain unfinished. The complete application goal remains active. Raw research
notes remain uncommitted; nothing was pushed.

## Paste continuation checkpoint

2026-10-29: `1212d9b58` makes stock `paste-buffer` retain its chosen pane and
converted bytes through input backpressure. The move-only `PanePaste` shares
selection and admission with native paste methods, which retain immediate
backpressure errors. Existing command continuations own the wait; each queue
can retain one bounded 256-KiB paste. Cancellation discards unadmitted bytes,
and missing or closed destinations fail their group without retargeting.

The initial regression demonstrated rejection before the change. Native tests
now compare complete payloads through output cursors and cover cancellation,
buffer replacement/deletion, changed selection, failed destinations, unrelated
groups, and wrong-server ownership. Unmodified tmux 3.4 and 3.7 clients pass a
FIFO-driven wait and full-payload digest check while another client progresses.
Independent review found no production defect; the documentation distinguishes
the early control guard from admission and eventual PTY delivery.

| Check | Result | Whole-command seconds |
|---|---|---:|
| Native/language/type/format/generation mid loop | PASS | 12.07 |
| Development CTest | PASS: 514 entries | 13.75 |
| Analysis rebuild | FAIL: five-minute budget exceeded | 300.27 |
| Remaining analysis and installed consumers | PASS: cached continuation | 58.11 |
| Documentation inventory and controlled failures | PASS | 160.56 |
| Sanitizer build, CTest, and fault probes | PASS: 514 entries | 161.63 |
| Protocol, terminal, and format fuzzing | PASS | 1.64 |
| Installed Python and Node consumers | PASS | 69.35 |
| Independent source build and installed C++ consumer | PASS | 123.75 |
| GCC and C++26 configure/build/test | PASS: 514 entries each | 244.65 |

Analysis completed 303 of 318 required rebuild steps before its unchanged
deadline. The preserved failure is separate from the 15-step continuation;
all 440 sources are now current, but rebuild timing remains unresolved.
No diagnostics, deadlines, or tests were weakened. The earlier sanitizer timing
concern also remains recorded; this run passes without diagnostic-only options.

Fix analysis rebuild timing before adding more tests. Prefix continuations,
`detach-client`, canonical default definitions, mutable key tables, wider
after-hooks, and public hook diagnostics remain unfinished. The full application
goal remains active. Raw research notes remain uncommitted; nothing was pushed.

## Command test boundary checkpoint

2026-10-29: `37bc59884` separates target capture, queued defaults, and relative
pane targets. `eda8e4ea5` separates prompt ownership, command-prompt execution,
window-key commands, and command-output hooks. All 35 test definitions remain
unchanged, including parameter values and their naming function. Discovery
retains all 514 names, execution labels, and timeouts; source navigation follows
the relocated definitions.

The shared control-client fixture has its own analyzed source. Independent
review caught the initial header-only placement outside the diagnostic filter;
the final declaration/definition split preserves direct analysis. A copied
fixture with deliberate division by zero fails with the expected fatal analyzer
diagnostic and produces no object. Both isolated comparisons retain the same
42 distinct diagnostic meanings before and after relocation.

Single isolated samples show the scheduling tradeoff:

| Original test unit | Original CPU seconds | Longest new step | Combined new CPU seconds |
|---|---:|---:|---:|
| Command targets | 33.71 | 16.92 | 40.42 |
| Prompt and client selection | 37.55 | 23.30 | 43.63 |

Separating the cases adds parsing work while shortening the longest individual
steps. The final cold gate removes all 449 audited outputs first, then checks
446 sources, three header caches, and installed consumers in 266.63 seconds.
Ten workers remain configured. A twelve-worker trial exceeded 300 seconds and
was reverted; its failure remains separate from the final passing evidence.

| Check | Result | Complete command seconds |
|---|---|---:|
| Native/language/type/format/generation mid loop | PASS | 11.69 |
| Development CTest | PASS: 514 entries | 11.66 |
| Complete cold analysis and installed consumers | PASS | 266.63 |
| Documentation inventory and controlled failures | PASS | 159.33 |
| Sanitizer build, CTest, and fault probes | PASS: 514 entries | 53.91 |
| Protocol, terminal, and format fuzzing | PASS | 1.84 |
| Installed Python and Node consumers | PASS | 65.88 |
| Independent source build and installed C++ consumer | PASS | 119.79 |
| GCC and C++26 configure/build/test | PASS: 514 entries each | 57.45 |
| No-op development build | PASS | 0.08 |

The final checks used identical tracked inputs. Evidence is retained under
`_build/recovery-20261029/command-test-boundaries-*` and
`command-target-final-*`; isolated profiles are under
`_build/analysis-investigation/command-target-boundary-20261029/` and
`prompt-test-boundary-20261029/`. Independent review found no remaining issue.
Resume `send-prefix` and `detach-client`; H4, H5, and the complete application
remain unfinished. Raw research remains uncommitted. Nothing was pushed.

## Send-prefix command checkpoint

2026-10-29. Stock `send-prefix` selects the target session's primary or secondary
prefix at execution. Omitted and relative targets preserve queued membership;
explicit pane identities use activity among containing sessions. Active copy
modes invoke their registered key table. Program-input pressure retains one
byte, its pane, and server identity without repeating target or mode lookup.
Cancellation, deletion, closed input, and wrong-server resumption preserve
their distinct outcomes. Clientless mode commands use an existing insertion
owner; stale clients reject before child admission.

A separate protocol fix groups complete command syntax lines within native
note bounds, sharing the existing key-description grouping. The full-catalog
test exposed the report-entry overflow before this fix. Round trips preserve
every canonical syntax, command spelling, and support note across both
profiles and all three connection modes. Codec bounds remain unchanged.

Native tests cover mode routing, session activity, disabled prefixes, syntax
rejection, backpressure, cancellation, and destination failure. Owned tmux 3.4
and 3.7 comparisons verify shared-session selection, queued membership, and
the primary/secondary bytes delivered through PTYs. Cursor-based test output
collection is shared with paste continuations. Independent review identified
a missing stale-client insertion assertion; the corrected test exercises an
active queue owner and proves no child admission. Final review has no findings.

| Check | Result | Whole-command seconds |
|---|---|---:|
| Native/language/type/format/generation mid loop | PASS | 13.25 |
| Development CTest | PASS: 523 entries | 12.05 |
| Complete analysis coverage and installed consumers | PASS | 187.54 |
| Documentation with uncached compiler inventory and failure probes | PASS | 184.88 |
| Sanitizer build, CTest, and fault probes | PASS: 523 entries | 206.69 |
| Protocol, terminal, and format fuzzing | PASS | 1.89 |
| Installed Python and Node consumers | PASS | 129.87 |
| Independent source build and installed C++ consumer | PASS | 192.36 |
| GCC and C++26 configure/build/test | PASS: 523 entries each | 275.62 |
| No-op development build | PASS | 0.12 |

The concurrent documentation attempt exceeded 300 seconds during its failure
probes. The final run rebuilt the compiler inventory without competing builds
and passed under the unchanged limit. Retain serial scheduling for that gate.
Analysis audited 449 translation units and three precompiled-header sources;
cold analysis timing was not remeasured for this increment.

Evidence is retained under `_build/recovery-20261029/send-prefix-*`, including
failed attempts and hashes of validated source, test, and build inputs. All
final product checks used unchanged implementation inputs. Resume
`detach-client`, canonical default bindings, and mutable key tables. The
remaining after-hooks, client-sensitive mode dispatch, H4/H5, and full tmux
compatibility remain unfinished. Raw research remains uncommitted. Nothing
was pushed.

## Stock detach command checkpoint

2026-10-30. Stock `detach-client [-a] [-s target-session]` and its `detach`
alias use an entity-owned command declaration and the typed
`RequestClientDetach` action. Selection prefers the invoking attachment, then
live session and client activity. Session targeting takes precedence over
`-a`; every form requires an attached default client.

Pending departure retains caller targets and the original session name through
repeated requests, ready continuations, and later attachment commands. New
keyboard and control input stops. Bounded command passes settle ready work
before terminal restoration and the existing departure handshake; unresolved
waits are cancelled. Native detachment reports restoration errors directly.
Sustained commands from other clients can postpone departure. `-t`, `-P`, `-E`,
and read-only attachments remain unsupported.

Native and real tmux 3.4/3.7 tests cover selection, cross-client wait chains,
queued targets, input rejection, session persistence, and terminal restoration.
Independent review has no remaining findings. A separate fixture correction
waits for actual PTY EOF: child exit followed by one read can exhaust the
64 KiB I/O budget before closure. Paste and send-prefix assertions retain
their closed-error and group-cancellation checks with the existing deadline.

| Check | Result | Whole-command seconds |
|---|---|---:|
| Native/language/type/format/generation mid loop | PASS | 14.89 |
| Development CTest | PASS: 532 entries | 12.21 |
| Complete analysis coverage and installed consumers | PASS | 6.33 |
| Documentation inventory and controlled failures | PASS | 162.04 |
| Sanitizer build, CTest, and fault probes | PASS: 532 entries | 50.16 |
| Protocol, terminal, and format fuzzing | PASS | 1.54 |
| Installed Python and Node consumers | PASS | 65.36 |
| Independent source build and installed C++ consumer | PASS | 121.37 |
| GCC and C++26 configure/build/test | PASS: 532 entries each | 271.29 |
| No-op development build | PASS | 0.08 |

GCC exposed an out-of-order designated initializer before the final matrix;
the declaration now follows member order. One development hook-reference run
timed out while recorded CPU pressure rose from 30% to 51%. Its diagnostic
passed 22 cases in 1.75 seconds, with a 0.20-second slowest case; the complete
suite then passed within unchanged bounds. This does not qualify timing under
sustained host contention. A 100-iteration closure diagnostic exceeded its
10-second cap after 58 completed iterations; the bounded ten-iteration
confirmation passed. Failed attempts remain recorded separately.

Final checks used identical implementation inputs. Analysis covers 452
translation units and three precompiled-header sources; cold analysis timing
was not remeasured. Evidence and input hashes are retained under
`_build/recovery-20261029/detach-verified-*`, with earlier failures under
`detach-*` and `closure-*`. Continue with canonical default command definitions
and mutable key tables. Remaining after-hooks, H4/H5, and full tmux compatibility
remain unfinished. Raw research remains uncommitted. Nothing was pushed.

## Default key command checkpoint

2026-10-30. Default keys declare canonical commands and literal arguments beside
their entities. Startup validates those declarations against the command catalog
and retains parsed `CommandList` values. Runtime lookup admits the retained list
through `ClientCommandQueue`; per-key native adapters and duplicate operation
prerequisites are removed. Compatibility discovery includes escaped arguments.

Existing mappings and supported adaptations remain intact, including all 64
copy-mode key/action pairs. Paste retains the supported bare `paste-buffer`
behavior; copy-pipe defaults retain their server-buffer adaptation. Commands
resolve omitted targets from the queued context without fabricated arguments.
Copy-mode send-prefix inserts the matched action into its owning command root;
clientless insertion preserves captured session membership. Default detach uses
the deferred departure path and preserves ready command tails.

Tests prove startup rejection, one parse with fresh repeated executions,
literal semicolon retention, queue pressure, partial effects, suffix input,
mode differences, exact hook arguments, and retained completion ownership.
The initial split and copy-mode prefix regressions failed before conversion.
The complete suite then exposed a stale completed-root readiness flag: partial
Escape input could force zero-time polling until its decoder deadline. Admission
now retires completed observation state while preserving pending roots. The
busy-loop assertion remains unchanged. An older detach fixture now completes
the explicit departure transition before checking terminal restoration.
Independent review, including the scheduling correction, has no open findings.

| Check | Result | Whole-command seconds |
|---|---|---:|
| Native/language/type/format/generation mid loop | PASS | 11.80 |
| Development CTest | PASS: 533 entries | 12.37 |
| Complete analysis coverage and installed consumers | PASS | 172.77 |
| Documentation inventory and controlled failure probes | PASS | 213.02 |
| Sanitizer build, CTest, and fault probes | PASS: 533 entries | 162.34 |
| Protocol, terminal, and format fuzzing | PASS | 1.55 |
| Installed Python and Node consumers | PASS | 71.03 |
| Independent source build and installed C++ consumer | PASS | 135.52 |
| GCC and C++26 configure/build/test | PASS: 533 entries each | 215.86 |
| No-op development build | PASS | 0.09 |

Analysis covered 439 translation units and three precompiled-header sources.
This was dependency-current incremental coverage, not a new cold measurement.
Every gate retained its existing budget. Evidence and validated file hashes are
in `_build/recovery-20261029/default-keys-*`, including the failed regressions
and first complete-suite run. Final gates used unchanged implementation inputs.

Mutable key-table ownership, stock editing commands, generated Python/Node
interfaces, wider after-hooks, H4/H5, and full tmux compatibility remain open.
Raw research remains uncommitted. Nothing was pushed.

## Runtime key-table checkpoint

2026-10-30. `DefaultKeyBindingCatalog` freezes parsed startup definitions;
`ServerKeyTables` owns mutable table names and accounts for client-retained
objects. Bindings retain complete command bodies. Replacement validates before
publication, and admitted commands retain their original bodies through waits.
Removing the last custom binding drops its name without changing an existing
client selection; recreating the name creates a distinct object. Whole-table
removal resets clients selecting that exact object. Root recreation stays empty.

Ordinary keys resolve bindings at their FIFO position. Nonrepeating matches
reset selection before executing their body, allowing that body to select the
next table. Prefix, custom, and copy-mode misses retry root; a final fallback
miss is consumed. Table-capacity failures cannot wait behind their own key.
Successful attachment resets selection, and source recursion depth survives
inserted binding bodies. Mode injection retains the effective fallback client
separately from the input owner and captured pane membership.

Typed bind, unbind, table removal, inspection, and client-selection operations
serve stock commands and both bindings. Snapshots are copied and server-qualified.
Python exposes synchronous and asyncio methods; Node exposes promises. Generated
types, negotiated capability checks, bounded native decoding, and installed
consumers cover these operations. Successful selections through all three
language interfaces execute on one owned terminal in the shared-daemon test.

Stock support includes `bind-key`, `unbind-key`, `list-keys`, and
`switch-client -T` with the documented options. Real tmux 3.4/3.7 comparisons
cover retained selections, copy-mode routing, self-replacement, and waiting
bodies. The named listing quirk records presentation and output-channel limits.
Repeat timers, `Any`, mouse routing, note-only changes, quiet unbinding, and
read-only clients remain unsupported. Independent semantic and product reviews
have no unresolved correctness findings for this subset.

| Check | Result | Whole-command seconds |
|---|---|---:|
| Native/language/type/format/generation mid loop | PASS | 13.50 |
| Development CTest | PASS: 558 entries | 15.57 |
| Complete analysis coverage and installed consumers | PASS | 16.35 |
| Documentation inventory and controlled failure probes | PASS | 18.52 |
| Sanitizer configuration, build, CTest, and fault probes | PASS: 558 entries | 61.76 |
| Protocol, terminal, and format fuzzing | PASS | 2.22 |
| Installed Python and Node consumers | PASS | 103.57 |
| Independent source build and installed C++ consumer | PASS | 144.15 |
| GCC/C++26 cache trial, including builds and tests | PASS: 558 entries each | 267.15 |
| Final incremental GCC/C++26 matrix | PASS: 558 entries each | 54.96 |

Analysis covers 465 translation units and three cached-header sources. Earlier
analysis exposed an invalid enum test fixture; documentation exposed an
unresolved copied brief. Both were corrected without weakening their checks.
Review regressions caught table-retention, routing, and recursion-depth defects
before the final passes. The key-name parser also rejects a deliberate malformed
UTF-8 mutation in its controlled negative check. Research scripts required row
type annotations before the final mid loop could pass.

The first sanitizer check exceeded 300 seconds during compilation. The combined
GCC/C++26 check exhausted its 305-second watchdog: GCC compilation took 195.53
seconds and its tests took 29.01 before C++26 compilation began. Deduplicated
Ninja records show average occupied worker slots of 3.93 and 3.97 out of four.
Matched compiler profiles identify substantial repeated front-end work; the
three sampled sources have overlapping C++23/C++26 timing ranges. Dependency
metadata connects 277 objects to the public server facades and 285 to the new
key-table snapshot header. The original dirty-reason trace was not captured.

Private precompiled headers now extend the existing analysis approach to
sanitizer, GCC, and C++26 presets. Debug information, authored-header warnings,
instrumentation, source coverage, products, and budgets remain required.
Ordinary development and independent source builds remain uncached. Matched
GCC operation/test samples show lower compile CPU time; the complete sanitizer
cache trial passed in 220.90 seconds. Rebuild sets differ between the failed
compiler matrix and its passing trial, so no whole-build percentage or cold-build
guarantee is claimed. Serial consumer-memory samples exclude cache creation and
aggregate concurrent memory. GCC cache files occupy approximately 357 MiB.

Later pending-work diagnostics identify configuration regeneration after a
build-file edit. Both compiler builds report no work after configuration, then
pass all tests. Inspected LLVM and Ninja issues do not match the measured failure;
the repository issue tracker is disabled. Evidence, failed attempts, and input
hashes remain under `_build/recovery-20261029/runtime-keys-*`; raw research remains
uncommitted. Wider after-hooks, resumed suppression, H5, and full tmux compatibility
remain unfinished. Nothing was pushed.

## Build-cost investigation

2026-10-30. Fresh uncached GCC and C++26 builds each compile 479 sources with
four workers. Their compilation phases total 430.89 elapsed seconds and
1,655.79 compiler CPU-seconds. These are separate diagnostic phases: the first
GCC test run failed six entries because its diagnostic directory made socket
paths too long. All six passed with shorter fixture paths and the same binaries;
the separate C++26 run passed all 558 entries.

Process-specific accounting excludes unrelated processes from compiler CPU
totals. It does not remove effects from shared caches, memory bandwidth, CPU
frequency, or virtual-machine scheduling. Concurrent work was observed. The
original timeout has no such accounting, so its contention cannot be quantified.
CMake passes an explicit four-job limit to Ninja; independent builds do not
share a machine-wide limit. Ninja and Clang trace intervals measure elapsed time,
not CPU time.

CPU phase reports place about 94% of sampled rename/bind compilation in the front
end. Pinned CMake, Clang, and Ninja sources and inspected upstream issues support
repeated header processing as a measured cost; completed builds settle to no-ops.
No matching compiler or build-system defect was reproduced.

A fresh complete cached matrix passed in 273.33 seconds, including configuration,
cache creation, GCC and C++26 builds, and all 558 tests for each compiler. Each
build preserves the 479-source inventory and adds three cache sources. GCC
compilation took 140.39 seconds; C++26 took 70.66 seconds. This is one cold-output
pass on a shared host, with 26.67 seconds of margin. Operating-system caches were
not cleared; repeatability and aggregate peak memory remain unmeasured.

Keep private verification caches and ordinary development builds uncached.
Narrower native-operation and server-state dependencies remain a possible
experiment, without an asserted benefit or speculative ownership changes.
Research evidence stays uncommitted; application behavior is unchanged.

## Pane mode after-hook checkpoint

2026-10-30. `copy-mode` and `send-keys -X` declare their after-hooks beside their
typed adapters. Both use the shared flag parser and retain parsed arguments for
hook formats. Explicit pane targets reuse `send-prefix`'s session-activity and
window-membership resolution. Hook execution preserves the caller's defaults;
failed mode commands insert no hook. The generic command queue is unchanged.

The new native regression first failed on missing hook registration. Owned
tmux 3.4/3.7 comparisons verify shared-pane ownership, current matching links,
repeated flags, aliases, nested suppression, and failed-command ordering.
Both releases report a present `hook_flag_X` as `1` even for repeated flags.
Both reject `after-send-prefix`; the plan no longer treats it as a baseline hook.
Independent source review found no unresolved issues for this feature.

| Check | Result | Seconds |
|---|---|---:|
| Focused native and real-reference checks | PASS | 2.11 |
| Native/language/type/format/generation mid loop | PASS | 13.97 |
| Development CTest | PASS: 559 entries | 16.12 |
| Complete analysis and installed C++ consumers | PASS | 36.44 |
| Documentation inventory and controlled negatives | PASS | 205.22 |
| Documentation refresh with cached inventory | PASS | 18.53 |
| Sanitizer build, CTest, and fault probes | PASS: 559 entries | 65.12 |
| Protocol, terminal, and format fuzzing | PASS | 1.53 |
| Installed Python and Node consumers | PASS | 75.77 |
| Independent source build and installed C++ consumer | PASS | 164.30 |
| GCC/C++26 configure, build, and tests | PASS: 559 entries each | 82.45 |

All checks retain their existing budgets and include command startup.
Documentation rebuilt its callable inventory after header changes; the refresh
reused that inventory.
Evidence and unchanged reviewed input hashes are in
`_build/recovery-20261030/mode-hooks-*`. Wider command hooks, resumed suppression,
H5, and the complete application objective remain open. Nothing was pushed.

## Paste after-hook checkpoint

2026-10-30. `paste-buffer` declares `after-paste-buffer` beside its typed adapter
and uses the shared flag parser and qualified pane resolver. Repeated buffer
and target flags retain their values for hook formats; the last selects the
operation. Hook lookup and execution preserve the caller's command context.
The generic command queue is unchanged.

Native regressions retain bytes, pane, arguments, and the selected body through
input backpressure, buffer and hook replacement, and a nested waiting paste.
Cancellation removes unadmitted work. Removed panes and closed input fail the
waiting caller group while preserving its already-selected hook. Initial
errors select no hook. Owned tmux 3.4/3.7 comparisons cover aliases, repeated
flags, lowest matching window membership, empty automatic buffers, nested
suppression, and initial-error ordering.

The new regressions first failed on missing hook registration. The first mid
run exposed a custom test catalog missing the resolver's newly declared
selection dependency; the fixture now registers it explicitly. Independent
review approved the implementation after two support summaries were corrected.

| Check | Result | Seconds |
|---|---|---:|
| Focused native paste checks | PASS: 6 tests | 0.10 |
| Real stock hook comparisons | PASS: both baselines | 2.33 |
| Native/language/type/format/generation mid loop | PASS | 12.05 |
| Development CTest | PASS: 559 entries | 15.54 |
| Complete analysis and installed C++ consumers | PASS | 38.30 |
| Documentation inventory and controlled negatives | PASS | 168.94 |
| Sanitizer build, CTest, and fault probes | PASS | 66.54 |
| Protocol, terminal, and format fuzzing | PASS | 1.60 |
| Installed Python and Node consumers | PASS | 79.93 |
| Independent source build and installed C++ consumer | PASS | 137.57 |
| GCC/C++26 configure, build, and tests | PASS: 559 entries each | 67.25 |

All gates retain their existing budgets, include startup, and run sequentially.
Evidence and unchanged reviewed input hashes are in
`_build/recovery-20261030/paste-hook-*`. Wider command hooks, resumed server-queue
suppression, explicit firing, H5, and full tmux compatibility remain open.
Raw research stays uncommitted. Nothing was pushed.

## Resize and layout after-hook checkpoint

2026-10-30. `resize-pane` and `select-layout` declare their after-hooks beside
their typed adapters. Shared flag parsing retains repeated values for hook
formats; the last target or dimension selects execution. Resize hooks retain
the resolved pane's session membership. Explicit layout targets retain that
membership's active pane before mutation; omission preserves the queued pane.
Both commands preserve caller context and use the existing command queue.

Native regressions and owned tmux 3.4/3.7 comparisons cover linked targets,
repeated flags, successful no-ops, failures, and nested suppression. Neither
baseline declares `after-next-layout` or `after-previous-layout`. Omitted
inactive layout-pane retention has native and stock-source evidence; the new
real-reference fixture covers explicit targets. Independent review approved
the change after correcting a stale README support statement.

The new hook regressions first failed on missing registration. Verification
then exposed an overlong test docstring and an obsolete duplicate-dimension
rejection. The corrected fixture compares repeated dimensions against both
stock releases. Failed runs remain in the evidence directory.

| Check | Result | Seconds |
|---|---|---:|
| Development rebuild | PASS | 5.92 |
| Focused native checks | PASS: 23 tests | 0.11 |
| Real stock hook comparisons | PASS: both baselines | 2.44 |
| Native/language/type/format/generation mid loop | PASS | 14.01 |
| Development CTest | PASS: 561 entries | 14.18 |
| Analysis and installed C++ consumers | PASS | 35.64 |
| Documentation inventory and controlled negatives | PASS | 182.61 |
| Sanitizer build, CTest, and fault probes | PASS | 67.87 |
| Protocol, terminal, and format fuzzing | PASS | 1.58 |
| Installed Python and Node consumers | PASS | 74.11 |
| Independent source build and installed C++ consumer | PASS | 135.54 |
| GCC/C++26 configure, build, and tests | PASS: 561 entries each | 74.37 |
| Development no-op build | PASS | 0.09 |

Timings include command startup. Expensive gates ran sequentially with unchanged
budgets; these compiler and analysis checks were incremental. Reviewed input
hashes remain unchanged. Evidence is in `_build/recovery-20261030/layout-hooks-*`.
Wider command hooks, resumed server-queue suppression, explicit firing, H5,
and full tmux compatibility remain open. Raw research stays uncommitted.
Nothing was pushed.

## Pane selection and split after-hook checkpoint

2026-10-30. `select-pane` declares `after-select-pane` beside its typed adapter
and inserts it only when active selection changes. Already-active selection
preserves caller defaults. `split-window` declares `after-split-window` and
retains its created pane for the hook and subsequent caller commands. Both
use the shared flag parser and session-qualified pane resolver. Exact targets
select the most active containing session and its current matching or lowest
window membership; omitted and relative targets preserve queued membership.
The generic command queue and native pane operations are unchanged.

Native regressions and owned tmux 3.4/3.7 comparisons cover linked ownership,
created panes, no-ops, repeated flags, errors, and nested suppression. Native
checks also retain captured targets after active selection changes before
delivery. The new hook regressions first failed on missing registration;
independent review approved the implementation. Detached splitting, conflicting
orientations, and additional pane-selection flags remain unsupported.

The full development suite exposed a separate EOF fixture race: a session
child could briefly inherit the test's PTY slave before closing descriptors.
A controlled inheritance probe reproduced the delayed EOF without sleeps.
Spawning the session before opening the unrelated fixture PTY removes that
dependency while preserving every closure and prefix-routing assertion.
This test correction is a separate local commit.

| Check | Result | Seconds |
|---|---|---:|
| Final development rebuild | PASS | 3.56 |
| Focused native checks | PASS: 42 tests | 0.14 |
| Real stock hook comparisons | PASS: both baselines | 2.97 |
| Native/language/type/format/generation mid loop | PASS | 13.47 |
| Development CTest | PASS: 563 entries | 16.01 |
| Analysis and installed C++ consumers | PASS | 47.40 |
| Documentation inventory and controlled negatives | PASS | 189.43 |
| Sanitizer build, CTest, and fault probes | PASS | 68.96 |
| Protocol, terminal, and format fuzzing | PASS | 1.57 |
| Installed Python and Node consumers | PASS | 73.74 |
| Independent source build and installed C++ consumer | PASS | 139.18 |
| GCC/C++26 configure, build, and tests | PASS: 563 entries each | 69.55 |

Timings include command startup. Expensive gates ran sequentially with unchanged
budgets; analysis and compiler-matrix builds were incremental. Tested input
hashes remain unchanged. Evidence, including failed runs, is in
`_build/recovery-20261030/pane-selection-hooks-*`; the descriptor probe is
`pty-inheritance-probe.log` in that directory. Wider command hooks, resumed
suppression, explicit firing, H5, and full tmux compatibility remain open.
Raw research stays uncommitted. Nothing was pushed.

## Session and window creation hook checkpoint

2026-10-30. `new-session` and `new-window` declare their after-hooks beside
their typed adapters. Each retains the created membership and initial pane
for hook lookup and execution. Detached creation preserves caller defaults
and attachment. Successful attachment or window selection updates caller
defaults; window selection does not change client attachment.

Stock and local session creation share flag declarations and validation.
Stock hook facts retain grouped flags, repeated names and targets, and literal
shell arguments. The local client still serializes final option values;
preserving its original flag occurrences remains open. Extra creation flags,
name-format expansion, arbitrary argument vectors, and session groups remain
outside the implemented subset.

Native tests retain created targets through later selection changes. Owned
tmux 3.4/3.7 comparisons cover detached and attached creation, window selection,
repeated flags, errors, and nested suppression. The reference fixture establishes
caller defaults through an actual selection change; selecting an already-active
window does not establish that context. The generic queue and native creation
operations retain their existing responsibilities. Independent review approved
the change after clarifying the attachment wording.

The new regressions first failed on undeclared hooks and unsupported grouped
flags. Verification also exposed a fixture missing `ReadWindow` and a lost
flag name in local admission errors. The fixture now supplies that required
operation without changing its omission assertions. A separate diagnostic
commit identifies the missing-value flag; its native assertion failed before
the fix, and the existing CLI test proves rejection precedes server startup.

| Check | Result | Seconds |
|---|---|---:|
| Final development rebuild | PASS | 1.15 |
| Focused native checks | PASS: 71 tests | 0.52 |
| Local startup integration | PASS | 0.53 |
| Native/language/type/format/generation mid loop | PASS | 12.70 |
| Development CTest, including real stock comparisons | PASS: 566 entries | 14.80 |
| Analysis and installed C++ consumers | PASS | 40.26 |
| Documentation inventory and controlled negatives | PASS | 195.68 |
| Sanitizer build, CTest, and fault probes | PASS | 71.57 |
| Protocol, terminal, and format fuzzing | PASS | 1.72 |
| Installed Python and Node consumers | PASS | 88.92 |
| Independent source build and installed C++ consumer | PASS | 169.14 |
| GCC/C++26 configure, build, and tests | PASS: 566 entries each | 87.07 |
| Development no-op build | PASS | 0.38 |
| GCC no-op build | PASS | 0.24 |
| C++26 no-op build | PASS | 0.18 |

Timings include command startup. Expensive gates ran sequentially under unchanged
budgets; analysis and compiler-matrix builds were incremental. Code and test
hashes match the reviewed inputs. The later README clarification is outside
the Doxygen input sets. Evidence, including failed runs, is in
`_build/recovery-20261030/creation-hooks-*`. Remaining command hooks, resumed
suppression, explicit firing, H5, and full tmux compatibility remain open.
Raw research stays uncommitted. Nothing was pushed.

## Untargeted command after-hook checkpoint

2026-10-30. `bind-key`, `list-keys`, `unbind-key`, `set-buffer`, and
`list-sessions` declare their after-hooks beside their typed adapters. They
retain the selected client's target or recent-session fallback independently
of queued caller defaults. Successful no-ops insert hooks; errors and commands
without a session insert none. The generic queue is unchanged.

Owned tmux 3.4/3.7 references corrected the initial assumption that queued
defaults select these hooks. Both references instead select the client-derived
target. Comparisons cover recent sessions, attached clients, repeated flags,
single and whole-table removal, absent bindings, errors, and nested suppression.
Native checks retain the original target after selection changes and preserve
the caller's subsequent context. The corrected regressions first passed against
both references and failed against the candidate's undeclared hooks.

Buffer storage and session listing now use declared flag syntax. Hook facts
retain every occurrence while the final value selects storage or rendering.
The retained-byte fixture uses 40 KiB bodies to account for the additional
parsed-argument copy: two bodies fit and a third fails. The 256 KiB limit and
all rejection, replacement, and recovery assertions remain unchanged.
Independent review found no material defects.

| Check | Result | Seconds |
|---|---|---:|
| Final development rebuild | PASS | 2.37 |
| Focused native checks | PASS: 46 tests | 0.52 |
| Real stock hook comparisons | PASS: both baselines | 0.87 |
| Native/language/type/format/generation mid loop | PASS | 14.51 |
| Development CTest | PASS: 568 entries | 17.39 |
| Analysis and installed C++ consumers | PASS: 465 authored objects covered | 243.28 |
| Documentation inventory and controlled negatives | PASS | 215.21 |
| Sanitizer build, CTest, and fault probes | PASS: 568 entries | 158.53 |
| Protocol, terminal, and format fuzzing | PASS | 1.75 |
| Installed Python and Node consumers | PASS | 90.02 |
| Independent source build and installed C++ consumer | PASS | 163.23 |
| GCC/C++26 configure, build, and tests | PASS: 568 entries each | 234.30 |
| Development no-op build | PASS | 0.69 |
| GCC no-op build | PASS | 0.29 |
| C++26 no-op build | PASS | 0.22 |

Timings include command startup. Expensive gates ran sequentially under unchanged
budgets; analysis and compiler-matrix builds were incremental. Ninja's saved
plans identify 223 object invalidations from `command_context.hpp` in each
compiler tree. Matrix records distinguish owned child-process CPU from elapsed
time; neither establishes an idle-host baseline. All 987 recorded input hashes
remain unchanged. The final goal and progress edits are outside documentation
inputs. Evidence, including failed runs, is in
`_build/recovery-20261030/untargeted-hooks-*`.

Remaining command hooks, original CLI flag occurrences, resumed suppression,
explicit firing, H5 binding diagnostics, and full tmux compatibility remain
open. Raw research stays uncommitted. Nothing was pushed.

## Read command after-hook checkpoint

2026-10-30. `display-message`, `list-panes`, and `list-windows` declare their
after-hooks beside their typed adapters. Hooks retain the resolved target
independently of enumerated rows, filters, later selections, and caller
defaults. Successful empty listings insert hooks; errors do not. Server-wide
listing still requires a valid target. A missing display session leaves printed
entity fields empty while its hook uses the queued/client fallback.

All three readers use declared flag syntax and the shared parser. Repeated
values remain available to hooks, while the final target, format, and filter
select execution. This removes their duplicate argument-parsing loop.

The native regressions first failed on undeclared hooks and targetless listing.
Owned tmux 3.4/3.7 references passed before the candidate implementation.
Comparisons cover retained targets, repeated flags, filtered empty output,
missing display fallback, errors, and nested suppression. Native checks remove
assignments and change selection after admission to verify retained bodies and
targets. Independent review requested literal primary-output assertions; those
now cover final formats and filters within the same fixtures. The reviewer
approved the resulting change.

| Check | Result | Seconds |
|---|---|---:|
| Final development rebuild | PASS | 2.53 |
| Focused native checks | PASS: 42 tests | 0.41 |
| Real stock hooks and read comparisons | PASS: 10 cases | 1.00 |
| Native/language/type/format/generation mid loop | PASS | 12.87 |
| Development CTest | PASS: 570 entries | 15.39 |
| Analysis and installed C++ consumers | PASS | 30.73 |
| Documentation inventory and controlled negatives | PASS | 170.78 |
| Sanitizer build, CTest, and fault probes | PASS: 570 entries | 68.56 |
| Protocol, terminal, and format fuzzing | PASS | 1.53 |
| Installed Python and Node consumers | PASS | 68.37 |
| Independent source build and installed C++ consumer | PASS | 129.74 |
| GCC/C++26 configure, build, and tests | PASS: 570 entries each | 74.94 |
| Development no-op build | PASS | 0.09 |
| GCC no-op build | PASS | 0.08 |
| C++26 no-op build | PASS | 0.09 |

Timings include command startup. Expensive gates ran sequentially under unchanged
budgets; analysis and compiler-matrix builds were incremental. Matrix records
distinguish owned child-process CPU from elapsed time. Both bindings remained
enabled. Of 987 recorded inputs, 986 remain unchanged; the final attribution
clarification limits the missing-target comparison to absent sessions. That
document and the final goal/progress edits are outside Doxygen inputs. Evidence in
`_build/recovery-20261030/read-hooks-*` retains the initial failures and the
earlier documentation run interrupted to strengthen the reviewed assertions.

Remaining command hooks, original CLI flag occurrences, resumed suppression,
explicit firing, H5, and broader target parity remain open. In particular,
partial missing display targets still discard resolved ancestor context;
live-session/missing-window and live-window/missing-pane comparisons remain
required. Raw research stays uncommitted. Nothing was pushed.

## Assignment command after-hook checkpoint

2026-10-30. `set-option` and `set-hook` declare their after-hooks beside their
typed adapters. Assignment storage remains independent of the command target:
global assignments may select a session's hook, and missing optional targets
fall back through queued/client context. Without a session, global assignments
remain valid and insert no automatic hook. Assignment failures preserve group
failure behavior.

The shared command parser retains repeated flags and their original values.
The final target selects execution; `-g` selects global storage. `set-hook`
selects its automatic body after assignment, so self-replacement uses the new
body and local removal exposes an inherited body. Automatic after-hooks precede
explicitly fired bodies through generic staged-list ordering. Neither stock
baseline declares a separate `after-set-window-option` hook.

Native tests preserve admitted targets and bodies across selection changes and
assignment removal. Literal state assertions cover option storage and final
flag values; registration tests omit each required operation independently.
Owned tmux 3.4/3.7 comparisons cover fallback, repeated flags, nested suppression,
self-replacement, inherited removal, errors, and explicit firing order. The
reference expectations passed before candidate implementation; undeclared hooks
and incorrect insertion order produced separate failing regressions.
Independent review approved the final implementation and test routing.

The sanitizer run exposed a structural test-group limit: one five-second CTest
entry had accumulated 38 reference cases. A verbose diagnostic reproduced the
timeout, while each stock-release subset passed in about three seconds and no
individual call exceeded 0.25 seconds. Complementary pytest selections now run
the baselines separately. Collection confirms 19 cases in each group, with no
overlap or omission. Per-entry and whole-gate deadlines remain unchanged.

| Check | Result | Seconds |
|---|---|---:|
| Final development build | PASS | 0.66 |
| Focused native checks | PASS | 0.24 |
| Native/language/type/format/generation mid loop | PASS | 13.01 |
| Development CTest | PASS: 572 entries | 15.56 |
| Analysis and installed C++ consumers | PASS | 2.57 |
| Documentation inventory and controlled negatives | PASS | 16.62 |
| Sanitizer build, CTest, and fault probes | PASS: 572 entries | 58.74 |
| Protocol, terminal, and format fuzzing | PASS | 1.65 |
| Installed Python and Node consumers | PASS | 77.02 |
| Independent source build and installed C++ consumer | PASS | 140.53 |
| GCC/C++26 configure, build, and tests | PASS: 572 entries each | 153.85 |
| Development no-op build | PASS | 0.09 |
| GCC no-op build | PASS | 0.09 |
| C++26 no-op build | PASS | 0.10 |

Timings include command startup. Expensive checks ran sequentially with both
bindings enabled. Analysis and documentation initially passed in 178.63 and
188.21 seconds; the table records their rechecks after only CTest registration
changed. Compiler builds were incremental. Saved Ninja explanations identify
the expected shared-header invalidations; process records distinguish owned
child CPU from elapsed time without claiming an idle-host baseline. All 987
recorded inputs remain unchanged. Final goal/progress edits are outside those
inputs. Evidence, including earlier failures and the timeout diagnosis, remains
in `_build/recovery-20261030/assignment-hooks-*`.

Original CLI flag occurrences, resumed hook suppression and explicit firing,
H5 binding diagnostics, wider target/option support, and full tmux compatibility
remain open. Raw research stays uncommitted. Nothing was pushed.

## CLI creation argument checkpoint

Local `new-session`, its `new` alias, and bare startup preserve the supplied
arguments after shared validation. The CLI request owns those arguments and
the detached choice; the server supplies omitted defaults. Repeated flags keep
their hook values, and an omitted command does not invent `hook_argument_0`.
Both process roles still validate wire capacity before connection or startup.

Owned comparisons exercise detached creation against the C++ server and tmux
3.4/3.7. C++ PTY tests cover attached and bare creation, shell input, detachment,
terminal restoration, and persistent sessions. The repeated-name regressions
failed before the change. A separate omission probe compares the retained
pre-change GCC client with the corrected client: only the earlier client
reports `/bin/sh` as a supplied argument. Independent review found no
correctness issues; attached creation against stock servers remains outside
this new regression coverage.

| Check | Result | Seconds |
|---|---|---:|
| Development build | PASS | 1.88 |
| Focused native CLI and real-client checks | PASS | 1.30 |
| Native/language/type/format/generation mid loop | PASS | 13.97 |
| Development CTest | PASS: 572 entries | 16.36 |
| Analysis and installed C++ consumers | PASS | 6.53 |
| Documentation inventory and controlled negatives | PASS | 188.40 |
| Sanitizer build, CTest, and fault probes | PASS: 572 entries | 61.70 |
| Protocol, terminal, and format fuzzing | PASS | 1.55 |
| Installed Python and Node consumers | PASS | 81.69 |
| Independent source build and installed C++ consumer | PASS | 135.87 |
| GCC/C++26 configure, build, and tests | PASS: 572 entries each | 63.13 |
| Development/GCC/C++26 no-op builds | PASS | 0.09 / 0.08 / 0.09 |

Timings include each command's startup. Expensive checks ran sequentially;
compiler builds were incremental, and the complete combined matrix retained
its 300-second budget. Normal development uses C++23 without precompiled
headers, with both bindings enabled. All 1,055 recorded inputs remain unchanged;
final goal/progress edits are outside those inputs. Evidence and negative
controls remain in `_build/recovery-20261030/cli-hook-arguments-*`.

Resumed hook suppression and explicit firing, H5 binding diagnostics, wider
target/option support, and full tmux compatibility remain open.

## Hook resumption checkpoint

A native wait fixture now renames a session inside its resumed callback.
The server queue suppresses the resulting hook event; a separate client queue
admits that event. Both mutations commit. Existing waiting-definition coverage
also proves that other clients' mutations remain observable between turns.

Owned tmux 3.4/3.7 comparisons exercise commands after waits and terminal key
after-hooks. Selected bodies survive replacement, automatic hooks remain
suppressed, explicit hooks fire, and independent clients continue to progress.
Three temporary production defects each fail the intended assertions; restoring
the guards passes again. Production code is unchanged. Independent review has
no remaining findings.

The live catalog's 22 after-hook names match both pinned stock declaration
tables for registered command spellings. Both real baselines accept those names
and reject `after-delete-buffer`, `after-show-hooks`, `after-send-prefix`, and
`after-set-window-option`. This checks catalog completeness; command-specific
tests separately establish routing and firing behavior.

| Check | Result | Seconds |
|---|---|---:|
| Development build | PASS | 4.33 |
| Focused native and reference checks | PASS | 0.14 / 2.08 |
| Native/language/type/format/generation mid loop | PASS | 14.14 |
| Development CTest | PASS: 573 entries | 18.65 |
| Analysis and installed C++ consumers | PASS | 35.52 |
| Documentation inventory and controlled negatives | PASS | 203.71 |
| Sanitizer build, CTest, and fault probes | PASS: 573 entries | 74.54 |
| Protocol, terminal, and format fuzzing | PASS | 1.70 |
| Installed Python and Node consumers | PASS | 164.09 |
| Independent source build and installed C++ consumer | PASS | 221.81 |
| GCC/C++26 configure, build, and tests | PASS: 573 entries each | 77.72 |
| Development/GCC/C++26 no-op builds | PASS | 0.10 / 0.09 / 0.09 |

Timings include command startup. Expensive gates ran sequentially, and the
combined compiler matrix retained its 300-second budget. Compiler builds were
incremental; standalone validation used an independent source build. All 1,055
recorded inputs remain unchanged; final goal/progress edits are outside those
inputs. The initial Ruff failure, corrected docstring, deliberate defects,
restored passes, catalog audit, and gate results remain under
`_build/recovery-20261030/hook-resumption-*`.

H4 execution requirements are complete for the registered commands. H5 binding
diagnostics, wider command/key/target support, and full tmux compatibility remain
open. Research remains uncommitted. Nothing was pushed.

## Hook diagnostics checkpoint

`hook.diagnostics` now returns copied failures separately from primary mutation
results. C++, synchronous/async Python, and Node promises expose the same owned
subjects, candidate targets, structured errors, and cumulative loss count.
Command flags and positional values preserve their bytes. Retention keeps at
most 64 failures within 128 KiB of text; reads neither drain records nor await
pending hooks. Invalid error bytes use the existing startup escaping helper,
with rendered bytes charged before retention.

Native, stock 3.4/3.7, and terminal-key checks preserve committed effects when
hooks fail. A held FIFO proves independent progress and preservation of pending
bodies after replacement, cancellation after primary success, and connection
closure. A real-daemon proxy separately withholds a successful mutation reply:
cancellation reports possible effects, preserves exactly one mutation and its
hook failure, and causes no retry. Installed Python and Node consumers observe
those diagnostics through packaged products. Independent review has no remaining
findings.

A controlled loss-count defect fails its assertion and restoration passes.
Malformed-wire coverage also rejects a 16-bit scope whose high byte would be
lost by early enum narrowing; that case failed before the correction. The
invalid-UTF-8 regression and duplicate-documentation failure remain recorded
alongside their restored checks.

| Check | Result | Seconds |
|---|---|---:|
| Native/language/type/format/generation mid loop | PASS | 12.43 |
| Development CTest | PASS: 576 entries | 15.19 |
| Analysis and installed C++ consumers | PASS | 41.11 |
| Documentation inventory and controlled negatives | PASS | 191.01 |
| Sanitizer build, CTest, and fault probes | PASS: 576 entries | 186.78 |
| Protocol, terminal, and format fuzzing | PASS | 1.59 |
| Installed Python and Node consumers | PASS | 112.05 |
| Independent source build and installed C++ consumer | PASS | 137.89 |
| GCC/C++26 configure, build, and tests | PASS: 576 entries each | 250.40 |
| Development/GCC/C++26 no-op builds | PASS | 0.96 / 0.09 / 0.09 |

Timings include startup and setup. Expensive gates ran sequentially; the
compiler builds were incremental and their combined budget remained 300 seconds.
Standalone validation built an independent source tree. Normal development
retains C++23, both bindings, and no precompiled headers. All 1,019 first-party
inputs retained their hashes and file set; research and final goal/progress
edits are outside that audit.

The earlier broad analysis rebuild failed at 300.10 seconds after 435 of 444
steps. The local verification wrapper terminated the check driver before its
separate Ninja session was cleaned up, allowing those workers to finish later.
That run's child CPU total is incomplete. The wrapper now allows the check's
own deadline cleanup and still rejects elapsed overruns. Final coverage passes;
its incremental timing does not establish broad-rebuild headroom or quantify
other-agent contention. The failed and interrupted runs remain under
`_build/recovery-20261030/hook-diagnostics-*` and `h5-*`.

H5 is complete for the supported hooks and commands. Broad analysis headroom,
wider command/key/target support, and full tmux compatibility remain open.
Research remains uncommitted. Nothing was pushed.
