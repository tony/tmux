# Command definitions, contexts, and queue ownership

Reusable definitions, fresh prepared requests, admission-owned contexts, stable
queue items, deferred insertion, and bounded literal source-file execution are
implemented, including server-owned startup configuration and entity hooks.
Supported [command hooks](#command-hooks) retain their declared target and
argument facts. Further command declarations and full grammar remain pending.
[The source study](research/2026-10-14/tmux-cpp/configuration-hooks/report.md)
records the measured boundaries and remaining compatibility questions.

Keep one command engine. Stock input, configuration, sourced files, hooks, and
key bindings create definitions and admit executions to that engine. Native
entity calls keep using the same C++ operations. Parsing, target resolution,
ordering, file traffic, and result delivery remain separate responsibilities.

## Names describe the lifetime

| Symbol | Meaning and owner |
|---|---|
| `CommandList` | Reusable command definitions and their parse-defined failure groups; retained by configuration, hook, or key owners |
| `PreparedCommand` | One move-owned typed request and its validated execution entry point; consumed once |
| `CopyModeAction` | Validated copy action and repeat count, independent of the pane resolved for each execution |
| `CommandContext` | One admission's invoking client, revalidated default target, source depth, and captured hook facts |
| `CommandQueue::Admission` | One execution's context, input source, and completion ownership |
| `CommandQueue::Item` | One stable owned prepared command with its continuation, or one ordered diagnostic |
| `CommandGroupId` | The failure group assigned to a definition; retained when that definition is invoked again |
| `CommandQueue::Turn` | One execution turn's privately prepared child batches |
| `HookCatalog` | Immutable supported hook names, scopes, and trigger declarations |
| `HookTable` | One owner's mutable, inherited numeric hook assignments containing command definitions |
| `HookEvent` | Copied event facts and candidate target identities awaiting ordered delivery |
| `AfterHookTargets` | Command-selected assignment owner and independent initial hook default |

`CommandList` shares immutable `CommandDefinition` storage. Registration parses
each value-owned request once; a const-qualified C++23 factory copies that
request into each move-owned `PreparedCommand`. Copies of a list retain its
failure group. Separately parsed lists receive distinct groups, even for
identical text. Control text and packed arguments produce one group per list.
Configuration entries retain their own physical source lines and failure groups,
with one shared immutable filename. `group_id()` returns zero for mixed groups;
queue admission uses each entry's group. Native and stock hook assignments retain
the same definitions.

Definitions copy exact decoded arguments and canonical command names without
borrowing parser or catalog storage. Prepared executions share those immutable
arguments for inspection while owning independent typed requests. Queue admission
prepares the entire list before publishing ownership or accounting. Repeated
admissions and cancellation preserve the definition; execution does not reparse
the retained arguments.

The 64-KiB command-input bound remains separate from storage admission. Each
retained hook member or queued execution is charged for its typed-request input
and its inspectable canonical arguments, including terminators. Sharing an
immutable definition does not reduce that per-member or per-execution charge.

`CommandContext` owns optional `ClientId` and `CommandTarget` values. The target
carries `WindowLinkId` with its session, window, and pane identities. A shared
window alone cannot identify session membership. Admission copies these fixed
identities; each command and resumed continuation borrows that admission's
mutable context. Neither retains an invocation reference or live entity pointer.
An absent client permits server-owned work; a stale claimed client is an error.
Attachment requires a client. Wait and lock validate it before consuming a
remembered signal or acquiring a lock; signal and unlock permit clientless work.

Default reads validate the entire session-to-membership-to-window-to-pane
relationship at execution. Invalid stored defaults fall back to the live client
attachment, then the most recently active session. Format capture retains that
fallback without changing the admission's current target. Explicit missing
targets retain their errors.
Defaults do not rewrite observed window or pane selection flags.

`split-window`, `select-pane`, `resize-pane`, `copy-mode`, `send-keys -X`, `send-prefix`, and `paste-buffer`
accept omitted pane targets. They validate the invoking client first, retain a
live queued target's exact membership and pane, and otherwise use attachment then session
activity. The command arguments remain unchanged; target resolution does not
synthesize `-t` flags. Copy commands preserve the caller's default and shared
selection; `send-keys -X` checks mode state and applies its prepared action to
the same resolved pane.

`send-prefix [-2] [-t target-pane]` selects the target session's effective
primary or secondary prefix at execution. An explicit `%pane` uses the most
active session containing its window, with that session's current matching
membership or its lowest matching index. Omitted and relative targets retain
their resolved membership. Neither form changes the caller's default target
or shared selection. `None` does nothing after target validation.

In copy mode, the prefix invokes the registered `copy-mode` or `copy-mode-vi`
binding selected by the window's effective `mode-keys`; an unbound key does
nothing. Clientless commands carry no invented client identity. Ordered
binding bodies insert into their existing queue; only a real client retains
terminal input. Client-sensitive mutable bindings still require a separate
target-client selection contract.

Program input retains one byte, its pane, and server identity across pressure.
Later prefix changes, selection changes, or copy-mode entry do not redirect
that pending byte. Cancellation discards unadmitted input; missing panes,
closed input, and wrong-server resumption fail the command group. Success
means admission, not PTY delivery. tmux 3.4 and 3.7 do not declare an
`after-send-prefix` hook.

Paste requests retain buffer selection separately from the unresolved pane.
Execution resolves the pane once. The shared `PanePaste` value captures its
server identity, concrete pane, and converted buffer bytes. Pasting preserves
the caller's default and shared selection. Native paste methods return
backpressure immediately; the stock command retains the value and retries
admission after readiness. Buffer replacement, deletion, and later selection
changes cannot alter a waiting paste. Pane removal or closed input fails its
group; cancellation discards unadmitted bytes. Admission is atomic and can
precede PTY delivery. As with `wait-for`, the initial control guard can precede
continuation completion; the remaining commands in its group run only after
admission.

Only the queue head can suspend. A waiting paste therefore retains at most
256 KiB beyond the queue's separately bounded admitted command payload and
fixed ownership metadata. A compile-time check keeps this paste bound within
the pane input capacity. Other continuation resources, including source-file
acquisition and diagnostics, retain their own component limits.

These pane adapters retain `PaneTarget` values: exact identities or signed
`PaneOffset` values. `:.+[N]` and `:.-[N]` use the resolved window's active pane,
not the retained pane, and wrap through logical pane order. Omitted `N` means
one; explicit counts must be decimal values in `1..2147483647`. Counts reduce
by the pane count before lookup. A retired queued pane invalidates the entire
default before offset lookup, even when the window survives. Resolving an
offset copies the resulting pane into the resolved membership without changing
caller context; selection and split adapters retain their existing update rules.
The strict count grammar rejects malformed, zero, and oversized offsets before
effects. The pinned stock releases can treat these invalid counts as no-ops.

`next-layout`, `previous-layout`, and `select-layout` accept omitted window
targets. They share `resolve_default_command_target` with the pane adapters,
discarding a queued target whose pane has disappeared while its
window survives. Fallback does not repair the caller's stored context. Resize
requests retain relative adjustments, absolute dimensions, or a zoom toggle
independently of their pane; native requests receive the resolved identity.
Resize and layout commands preserve caller context even when zoom changes the
shared active pane.

Stock selection adapters update command defaults at their successful boundaries.
Changed pane/window selections, splitting, navigation, selected window creation,
and attachment carry their resulting targets into suffix commands. Already
selected panes/windows and detached creation preserve the independent default.
The native operations retain their entity contracts. For a bare pane identity,
the invoking client's containing session takes priority; otherwise a sole
containing session supplies membership. Ambiguous linked membership does not
reject the pane mutation: it clears the command default after success. Upstream
activity-based selection among linked memberships remains open; queue defaults
and mutation revisions must not impersonate activity evidence.

Planned hook execution copies target and key context, then creates fresh hook formats;
it does not inherit arbitrary parent formats or change its parent's state.
Source file/line and bounded include ancestry belong to the context, with no
fabricated client for server-owned work. Resolve live targets when execution
requires them; captured event names and identities remain event facts.

## Stable items preserve insertion and failure boundaries

The queue owns stable item and admission lists. Each item borrows its admission's
context and retains its own definition failure group. A pending continuation
stays with its consumed command's canonical metadata. Retirement destroys item
resources before releasing the context owner.

`enqueue`, `enqueue_observed`, and `CommandInvocation::insert` accept one list
or a span of separately parsed lists. One call admits all members atomically
with one mutable context and their original failure groups. Later members see
earlier target changes across suspension and failure; a failed group does not
discard separately grouped members. Definition spans are borrowed only during
admission; the queue owns the resulting requests.

Insertion copies the caller's context into separate child ownership. Distinct
insertion calls keep independent contexts. Invocation access exists only during
execution or resumption.
Accepted batches publish in request order after that call returns, before head
retirement or failure-group removal. Failed admission leaves the parent, suffix,
and earlier accepted batches intact. Direct catalog invocations have no queue
insertion route.

`enqueue_callback` admits move-owned work at the FIFO tail without a stock
command identity. It returns completion for that callback and every inserted
descendant. The callback receives the live invocation context when its turn
arrives; it can insert registered commands or return an owned continuation.
Resumption never invokes the original callback again. Both callback results
and resumptions omit control command guards; inserted commands keep their own
guards and after-hooks. Callback failures retire only that ungrouped item,
preserving accepted children and unrelated work.

Callback admission charges its declared owned payload bytes and retained hook
context against the same queue bounds. Callers must include captures retained
across suspension in that charge. Empty callbacks and capacity overflow reject
before publication or invocation. Queue cancellation releases callbacks and
continuations and cancels their unfinished completion observations. This
mechanism does not yet change terminal-key routing.

For a sourced list or hook, insertion orders the running parent, inserted
commands, then its original suffix. A suspended parent remains ahead of its
inserted children until it resumes. Its private insertion tail preserves batch
order across incomplete and completing resumes. Reentrant queue advancement
and a retained public iterator are forbidden. A list of owned items is the
initial container choice; changing it requires evidence that ownership and
ordering survive.

Children inherit the parent's input source and completion boundary. Admission
contexts remain separate; a child's context changes cannot replace the parent's
default. The original completion owner survives its own last command when
descendants remain. Only the event retiring its last remaining item finishes
that boundary; unrelated later submissions do not delay it. Each command still
produces one initial result; insertion itself creates no extra result.

Failure groups are definition identities. Upstream removes later matching
items throughout the queue, including later uses of the same stored group.
Do not replace that behavior with per-invocation failure IDs. Private item
ownership remains independent of failure grouping. Queue callbacks and
parse diagnostics must remain distinct from commands: a parse-error callback
is not a `command-error` hook trigger.

The existing 256-item and 256-KiB payload limits include waiting heads and accepted
staged batches. Rejection reserves no space. Contexts retain fixed-size identities;
admission and completion ownership stays bounded by queued work. A preparation
exception leaves that batch unpublished. If execution or resumption throws,
previously accepted batches publish, the consumed failing group retires, and the
original exception propagates. Earlier server effects remain committed.

Externally retained `CommandQueueItemId` values remain planned until file or job
ownership needs them; private stable nodes suffice for current insertion.
`SourceFileDiagnostic` is a concrete, ungrouped queue role: one deferred file
cause per item, without a command invocation or guard. Its origin distinguishes
plain read errors from configuration causes receiving `%config-error` records.
A whole cause batch is bounded and prepared before publication. Startup
completion uses admission retirement; hook events have separate completion roots.
Establish their callback, file, stored-definition, and server budgets with those
products. Keep them distinct from commands and from a general workflow executor.

## Server work uses the same engine

`Server::State` owns a server `CommandQueue` separately from
`StartupConfiguration`. The daemon advances server and client queues through
the same engine. Explicit `serve --config ABS_PATH` selection validates without
IO; omission disables loading. The first fully identified stock client or first
successful native request admits one clientless `source-file` execution.
Native negotiation can trigger this admission. Socket readiness, acquisition,
and configuration completion remain separate boundaries.

`StartupConfiguration` holds only the initial stock client until
`CommandQueueEvent::list_finished` retires the admission and every inserted
descendant or diagnostic. Later stock and native work can observe partial
state. Native-first admission holds no client. Disconnect drops the initial
hold without cancelling server work or selecting a replacement. The
`first_identified_client_starts_configuration` adaptation is reported when a
later identified client starts ahead of an older unidentified socket.

Clientless failures retain source locations and bounded single-line UTF-8
causes; successful printed output is discarded. Malformed bytes and ASCII
controls or DEL are escaped as `\xHH` before applying the 256-cause/128-KiB
retention limits. Native operation 62 exposes a non-consuming, server-owned
phase and cause snapshot through both bindings. Initial control delivery
queues `%config-error` records before command guards without changing the
client command's exit status. Ordinary pane error presentation remains open.
See [startup configuration](../README.md#startup-configuration) for selection,
API fields, and compatibility limits.

A `source-file` invocation waits for acquisition, inserts loaded groups, then
releases its head. Waiting for its descendants while retaining that head would
deadlock. Its later diagnostics can set the ordinary client's exit status
without converting every asynchronous read or parse error into failure of the
caller's group. Runtime errors skip the remaining parsed failure group; a file
parse error prevents all commands from that file. Later caller work follows
the measured continuation rules.

File acquisition is an owned readiness service. Stock file-transfer messages
belong to the protocol adapter; filename selection and command semantics
belong to configuration. Preserve invoking cwd and client/server route choices.
Startup file selection belongs to daemon startup because a stock client's
process option `-f` never appears in its command message. Environment
assignments have parse-time effects; a failed parse cannot promise rollback.

`SourceFileCommand` now uses the same catalog and queue for a literal file
subset. `SourceFileRead` owns one result/cancellation lease; the server's
`SourceFileReader` retains bounded acquisition records. Its shared completion
state contains no server, invocation, entity, or protocol borrows.
`ClientFileReads` alone maps those reads to stock stream identities, starting at
3 after stdout/stderr. Issued cancellations retain their slots until DONE or
connection closure. Local acquisition runs in the same C++ executable's helper
role; the daemon polls nonblocking pipes and pidfds and never joins a reader
thread. Successful shutdown drains owned resources within the existing bound.
Taking a result or destroying a lease does not prove retirement.

The invocation borrows the immutable command catalog again on every turn.
Acquisition suspends the source head, inserts completely prepared child files,
then releases the head before its children execute. Deferred file causes follow
accepted children and precede the caller suffix. Ordinary sourced attachment
rejects before file-command effects. Attached relative paths, globbing, and full
grammar remain explicit gaps; see the supported limits in
[the README](../README.md#source-files).
Source execution captures its resolved default target before acquisition;
external pane selection does not replace that file's initial context. An absent
target retains tmux's permission to run commands needing no target. Read-error
delivery still waits until acquisition finishes, whereas upstream may emit it
while the source head waits; preserve that timing gap as unfinished work.
Configuration lookahead removes LF continuations before classifying variables,
numeric percent tokens, or quoted comment markers. Physical source lines and
prior quote state remain separate from that logical-character lookahead.

## Hook delivery follows the mutation boundary

`HookTable` stores local overrides as numeric members containing reusable
`CommandList` values. Missing overrides, empty arrays, and occupied members
with no commands remain distinct. Replacement changes the whole local array;
append selects its first free index. Removing the final member retains the
empty override; unsetting the hook removes it. A copied body retains its
definitions and failure groups after assignment replacement or removal.

Each table permits 128 hook names of at most 128 bytes, 256 members, 1024
commands, and 256 KiB of names and retained command text including terminators.
Rejected updates preserve existing assignments. The table accepts validated definitions;
it does not parse commands, select inherited owners, or schedule execution.

`HookCatalog` copies immutable declarations contributed by `session_hooks`,
`window_hooks`, `pane_hooks`, and registered commands. Identical declarations
coalesce; conflicting scopes and invalid declarations fail before publication.
Each session, shared window, and pane owns its local table; the server owns
global session and window tables. `ServerHookTables` resolves strong owner
identities and validates the complete target relationship before copying
effective definitions. An empty local override ends inheritance. Pane hooks
inherit through their shared window, including its global defaults.

`Server` and native `ServerConnection` operations assign, append, replace or
remove an indexed member, unset, and inspect hooks. Each operation registers
under `hook/`; transports use the existing frozen operation catalog.
`HookOwner` selects `GlobalSessionHooks`,
`GlobalWindowHooks`, `SessionHooks`, `WindowHooks`, or `PaneHooks`; entity
selectors retain their strong identities. Supported-name lookup and live-owner
validation precede command preparation. Preparation uses the server-owned
command catalog, and invalid bodies leave existing assignments intact.

`set_hook` with absent command text stores an empty override. Present empty
text stores an occupied, empty member at index zero. Empty indexed bodies
remain visible and consume an index; removing the last member retains the
empty override. `unset_hook` removes that override and restores inheritance.

`Server::hooks` returns a server-qualified `HookTableSnapshot` of supported
names, declared inheritance scopes, and local assignments for the selected owner. Absent overrides,
empty arrays, and empty indexed bodies remain distinct. `CommandSnapshot`
copies canonical names and exact decoded argument bytes. Inspection does not
materialize inherited bodies or retain executable definitions.

Python exposes these owners as concrete classes and decoded arguments as
`list[bytes]`. Node exposes a `HookOwner` discriminated union and `Buffer[]`
arguments. Both use the shared C++ connection; asyncio and Node promises use
the existing bounded request schedulers. Native inspection validates server
and owner identity, closed tags, counts, and member order before returning a
snapshot. Catalogs advertise at most 128 supported declarations.

Assignment completion commits the local table; it does not execute the body.
Entity mutation completion reports the primary effect, while automatic hooks
run separately. A body can finish with `wait-for -S name`, and a consumer can
await `wait_for_signal` or `waitForSignal` to observe that point. A separate
indexed signal member can survive another member's failure. Hook failures
are copied through `hook_diagnostics` in C++/Python and `hookDiagnostics` in Node.
Hook bodies can suspend on `source-file` acquisition. The server queue retains
their selected definitions while other clients continue. Clientless `wait-for`
waits and locks fail before channel effects, matching stock tmux; signaling
and unlocking remain available. Supported command hooks and their target rules
are listed [below](#command-hooks).

`SetHookCommand` and `ShowHooksCommand` register stock assignment, firing, and inspection
beside the six native hook operations. Scope flags and target text remain
unresolved until execution. A named declaration determines scope; `-p` selects
a pane only for pane hooks, and `-g` selects global defaults unless pane-local
scope applies. Window identities remain valid across linked sessions. Supported
targets are exact session names or `$ids`, `session:window[.pane]` indices,
`@window`, `%pane`, and the current command target.

Stock literal empty unindexed assignment creates an empty override; empty
indexed text occupies its index. Empty append preserves an existing array and
creates an empty override when absent. Whitespace and comment-only bodies
occupy an empty member. Indices are bounded by `INT_MAX`; indexed `-a` replaces
that member. Unsupported names and `-R` fail before effects.

Stock inspection prints local assignments in name and numeric index order.
Absent locals print nothing; global supported declarations expose empty
defaults. Empty arrays print the name; empty members print `name[index]` and a
space. Canonical command names and exact arguments use the shared command-display
escaping also used by initial window names. Argument order is retained; stock
flag normalization is not reproduced.

`hook_inspection_uses_modern_escaping` declares tmux 3.7 display escaping:
tmux 3.4 can print an extra backslash before a variable prefix while executing
the same literal argument. `hook_assignments_validate_before_effects` declares
atomic failed updates: stock whole replacement may clear an existing array,
and first append may create an empty override before reporting a parse error.
The C++ operations preserve the previous table in both cases.

Session lifecycle and selection, window rename/layout/size/pane selection,
and pane mode changes capture a `HookEvent` at their shared mutation boundaries.
Its subject identity and name remain copied facts; its
candidate execution target must still be live at delivery. A stale candidate
falls back to the most recently active surviving session. Closure captures a
surviving candidate when the session disappears, preserving that choice if
it remains live. A targetless session hook can use global assignments.

Window events choose the most recently active session containing the window,
preferring its selected matching membership, then its lowest matching index.
Pane events retain their subject pane even when another pane is active.
Split, zoom, resize, unlink, natural exit, and command-output delivery use the
same capture path as explicit operations.

Accepted window renames notify even when the name is unchanged. Named layouts
notify for unzoom, multi-pane arrangement, and command completion separately.
Pane resizing notifies each requested axis with a border, including clamped
or unchanged geometry. Resizing the whole window emits layout then size;
a zoomed window first emits logical unzoom and rezoom layout notifications.
Only the final geometry is committed to pane terminals.
These notifications do not require a metadata revision change. Failed requests
preserve the existing validation-before-effects policy and emit no events.
Command-output parsing can fail after replacing a mode; that committed
transition still notifies. Appending to an existing output view does not.
Pane retirement clears an active copy or output-view mode and captures its
notification before erasing the pane and window facts. Removing a membership
does not retire panes while another membership retains their shared window.

Natural exit retains the existing C++ policy of preserving a surviving zoom
target. Stock tmux unzooms that case. Native hook observations consequently
omit that unzoom notification. Stock reports declare this difference as
`pane_exit_keeps_surviving_zoom`.

Each event enters the server command queue as an independent completion root.
The queue advances without requiring startup configuration. Delivery selects
current assignments and admits every selected member atomically. Selected
definitions survive assignment replacement while waiting; their captured
event text remains charged until the last descendant retires. Cancellation
releases pending registrations and suffix work without undoing the mutation.

`HookDiagnostics` retains admission, selection, command, and sourced-file
failures separately from startup causes. It keeps at most 64 records and
128 KiB of event/error text, including terminators, and counts omitted causes.
Hook failures do not change a successful primary mutation into a retryable
failure. Automatic daemon exit waits for the server command queue, including
suspended final-session hooks, even after all client connections close. A
closing hook can execute targetless commands using its captured event facts;
it does not retain the deleted session. Shutdown cancels outstanding source
reads and their suffix work.

`HookDiagnosticsSnapshot` qualifies captured identities with the server lifetime.
Its records own their names, subject facts, target identities, and `TmuxError`
values. The target is the candidate captured at invocation, independently of
later fallback or the command that failed. Command subjects copy parsed flags
in ASCII order, occurrence counts, exact repeated value bytes, and positional
bytes; they do not reconstruct the original command-line spelling. Explicit
firing remains distinct from entity events and command hooks.

Inspection reports retained failures at the read boundary without consuming them
or advancing hook execution. The first retained failures persist until server exit;
omitted failures increment a saturating `uint64_t` counter. Cancellation of
unstarted suffix work does not manufacture a failure record or increment that
retention-loss count. Error text uses the same bounded escaping as startup
diagnostics; escaping is charged before retention. Raw command values remain
unchanged.

The native operation is `hook.diagnostics` (identity 74), requiring the separate
`hook_diagnostics` capability. Its adapter checks the replying server identity,
subject and scope tags, identities, counts, flag order, and aggregate text bound.
Native negotiation retains its closed capability set; clients must recognize
every capability advertised by the daemon.
Async Python and Node use their existing bounded request schedulers and return
copied values; synchronous Python calls native code directly. Node translates
identities and the loss counter to `bigint`. Diagnostic
errors are values with conservative possible-effects metadata, separate from a
failed inspection request. Successful mutation results retain their primary-effect
meaning even when the resulting hook later waits, fails, or is cancelled.

### Command hooks

Command descriptions declare their after-hook beside the typed adapter. The
adapter supplies assignment lookup and initial context through `AfterHookTargets`.
A successful or valid waiting reply selects the body once and inserts its members
behind that command, ahead of children staged during its invocation. Resumption
does not repeat selection; an already-selected hook
also survives a failed resumption. The hook context is independent of its
caller, while all indexed members share that new context. Observed command
completion includes the inserted descendants.

`bind-key`, `list-keys`, `unbind-key`, `set-buffer`, and `list-sessions`
declare their corresponding `after-*` hooks. Their implicit hook target uses
the invoking attached client, then the existing session/client activity
selection, then the recent-session fallback. Queued defaults do not override
this client-derived target and remain unchanged for subsequent commands.
Selection copies the session, window membership, window, and pane before
hook admission; later selection changes do not replace those identities.
Successful no-ops still insert hooks. Errors insert none, and operation
without a session remains valid with no hook target. The common flag parser
retains repeated values for hook facts while `-b`, `-T`, and `-F` select their
last supplied value.

`display-message`, `list-panes`, and `list-windows` retain their resolved
target for hook lookup and execution. Row traversal and filtering never replace
that target, and successful empty filtered listings still insert the hook.
Server-wide listing retains normal target resolution, including missing-target
errors. Display's optional missing target leaves its printed entity context
empty; hook selection instead falls back through the live queued target,
invoking attachment, and recent session. Without any live target it inserts
no hook. All three preserve caller defaults and retain shared-parser flag facts.

`set-option` and `set-hook` retain the command target independently of the
assignment's storage scope. Global assignment may supply a target for hook
selection; failed optional lookup falls back through queued defaults,
attachment, and session activity. Successful assignments without any live
session insert no automatic hook. Assignment errors preserve the usual group
failure behavior. Shared parsing retains every target occurrence.

After-hook selection observes the completed assignment, including replacing
or unsetting `after-set-hook` itself. Explicit `set-hook -R` first captures
the requested body; its automatic after-hook then precedes that retained body
without changing either context or the caller's defaults. The queue preserves
staged-child admission limits and failure groups while ordering those bodies.
`setw` has no separately declared stock after-hook in either baseline.

`select-window`, `next-window`, and `previous-window` declare the same
`after-select-window` hook. The selected session owns assignment lookup.
A direct selection that changes nothing still fires the hook but preserves
the caller's current context, including another session's linked membership.
Changed selections and next/previous navigation establish the selected
membership as current. A failed selection does not fire the hook. Hook-local
selection cannot change its parent's command context or fire another automatic
after-hook.

Successful `copy-mode` and `send-keys -X` commands use their resolved pane
membership for hook lookup and execution without changing the parent's defaults.
Exact pane identities select the most active containing session and its current
or first matching link. Omitted targets and offsets preserve queued membership.
Mode command aliases and repeated flags retain their parsed hook arguments.

`paste-buffer` declares `after-paste-buffer` with the same pane-membership rules.
An empty default paste succeeds and selects the hook; initial target or buffer
errors do not. A waiting paste retains its original bytes, target, parsed flags,
and selected body. Later buffer or hook replacement cannot change them. A failed
resumption preserves that selected hook while dropping the caller's remaining
group; cancellation drops both. A nested paste retains hook suppression through
its own input-capacity wait.

`resize-pane` uses the same session-qualified pane lookup for its after-hook.
`select-layout` resolves one target before invoking its preset or cycle
operation. An explicit membership uses its active pane; omission preserves a
live queued pane even when it is inactive. Both commands retain grouped flags
and repeated values, run their hooks after successful no-ops, and preserve the
caller's context. Invalid targets or failed operations select no hook.
`next-layout` and `previous-layout` do not run `after-select-layout`; neither
declared stock baseline defines after-hooks for their own names.

`select-pane` inserts `after-select-pane` only when active selection changes.
It then replaces caller defaults with the resolved session membership and pane;
already-active selection preserves the caller and inserts no hook.
`split-window` retains its created pane for `after-split-window` and later caller
commands. Both use the same activity-based exact-pane lookup and retain omitted
or relative membership. Hook execution preserves that captured target even if
active selection changes before delivery. Initial errors select no hook.

`new-session` retains its new session's initial window membership and pane for
`after-new-session`. `new-window` retains the created window's membership and
pane for `after-new-window`. That membership's session owns hook lookup,
independently of the caller's earlier context. Successful
attachment or window selection updates caller defaults; detached creation
preserves them. Later selection changes do not replace the retained hook target.
Initial errors select no hook. Shared flag parsing retains grouped flags,
repeated names and targets, and the literal shell command for hook formats.
Local session creation uses the same declarations and validation, then sends
the original arguments through the selected stock wire profile. Repeated flags
retain every value, and an omitted command leaves `hook_argument_0` absent.
The server supplies its creation defaults without adding synthetic hook arguments.

Default prefix-`n`, prefix-`p`, and digit bindings admit these registered commands
through `ClientCommandQueue`. Navigation supplies no target flag; digits supply
`-t :=N`. This preserves their real `hook_arguments`. Targets resolve during
command execution. `ClientKeyInput` observes the admitted root and retains
suffix input until its commands and inserted hooks finish. Waiting roots allow
other clients and PTYs to progress; a prompt belonging to that root can still
receive editing input. All supported defaults use retained command definitions.
Runtime tables use the same admission path: replacement preserves bodies already
admitted, and each later key resolves the current binding at its FIFO position.
Custom bodies can select the next client table without losing that selection to
the matched key's reset. Repeat timers, mouse bindings, and `Any` remain unsupported.

Ordinary terminal keys enter the client's FIFO before binding or target lookup.
Earlier commands and their descendants finish first; a matched command body
inserts before later admissions. The client retains the bytes so a prompt can
consume them while its originating root waits, including a root in another
queue. Callbacks for keys already consumed by an editor do nothing. Departure
discards input without reusing identities retained by older callbacks.

Input storage remains bounded to 64 KiB, including admitted keys. Each readiness
turn admits at most 64 decoded keys. ASCII batching stays within one consecutive
admission burst. Queue admission pressure retains the undecided bytes and
resumes when capacity returns. Once a callback executes, insufficient space for
its command body consumes the key and reports an error without executing that
body; suspending the head for capacity would prevent later items from freeing
it. PTY backpressure instead suspends the callback until external progress.

`rename-window` declares `after-rename-window` with session-owned assignments.
The exact targeted membership supplies both lookup and initial hook context,
including when the shared window belongs to other sessions or is not selected.
The command expands its replacement against that window before mutation and
retains the original expression in hook arguments. Renaming changes neither
session selection nor the caller's default target. Failed renames insert no
after-hook; native renames produce entity events only.

`HookInvocation` owns committed entity facts or retains immutable parsed command
arguments. `CommandArgumentSyntax` declares supported flags and positional
bounds beside each after-hook command. Registration checks the reader contract;
`CommandArguments` parses once for typed request construction and later hook
inspection. Raw entered argv remains available for definition inspection.
Parsed text is charged to definition storage and hook retention.

Format readers carry these facts into each row, predicate, and missing-target
display context. Entity subjects supply only their captured identity and name
fields. Command hooks supply `hook_arguments`, positional `hook_argument_N`,
last-valued `hook_flag_X`, and ordered `hook_flag_X_N`. Presence flags expand
to `1` without indexed values. Unknown or absent fields expand empty and do not
appear in enumeration. Dynamic field names are owned; text views borrow the
retained invocation. Substituted text is never expanded again.

`hook_arguments` normalizes flag order and uses modern tmux escaping; the
existing `hook_inspection_uses_modern_escaping` adaptation covers its older
release differences. `pane_hook_formats_include_window` declares that pane
subjects expose their event-time window fields, matching tmux 3.7 where 3.4
omits them. The shared server uses one captured subject across callers.

Stock rename expands its replacement expression against the target before
mutation, while the hook retains that unexpanded expression. Unsupported format
grammar fails before renaming. Native rename continues to accept a literal name.

Hook text remains charged to its completion root until all descendants
retire. Selection or admission failures enter bounded diagnostics and preserve
the primary command result. Runtime hook failures retain ordinary command
error delivery and independent failure groups. The waiting contract has native
queue coverage; stock `load-buffer` remains unsupported.

Reference probes against tmux 3.4 and 3.7 confirm that malformed stock whole-hook
replacement can leave an empty local override. The declared atomic-assignment
adjustment preserves C++ state instead.

Record committed event facts from shared server operations, covering native,
stock, and interactive entry paths. Deliver notifications and schedule hook
commands after mutation regions. A metadata journal supplies observation
history; it does not replace ordered hook delivery or trigger replay.

Event hooks resolve live targets and definition inheritance at delivery.
Closed-object names remain captured facts; a dead local table must not be
forced into later lookup. Event lookup follows session, pane, then window
chains. Command after-hooks use the target session chain, declared primary
command name, and command arguments/flags. Waiting commands select their
initial after-hook once; resumption does not select a replacement body.
All selected members of one hook share its mutable execution context while
retaining separate definition failure groups. A later member observes an
earlier member's target changes even after failure; the caller's context
remains separate. Per-member copies would change this behavior.

Suppress automatic command hooks in hook contexts. Explicit `set-hook -R`
uses a separate insertion route, including inside a hook. Its name expands
against the original target, retaining valid session/window ancestors and
attached-client defaults when the full target cannot be resolved.
Body lookup then uses the selected target or most recent session fallback.
The chosen members share an independent execution context and retain their
definitions through waits and replacement. Only `hook` is supplied as a
trigger fact. Assignment flags and the optional body are ignored; unknown or
indexed names insert no members. Event suppression separately
depends on whether the server queue is currently executing a no-hooks item;
client-queue hook mutations may still produce later event notifications.
The server queue also suppresses hook events produced inside a resumed hook
continuation; mutations and metadata journal entries still commit. Between
execution turns, a suspended hook does not suppress other clients' hook events.
Commands after a wait retain automatic-hook
suppression while explicit firing still inserts its selected body.
Preserve those routes rather than introducing one global recursion switch.

Native queries remain queries. Native entity mutations produce domain events;
they do not fabricate a stock compound command or its argument formats.
Explicit command execution can invoke command after-hooks. Native completion
covers primary effects; an explicit hook signal observes a chosen execution
point, and copied diagnostics report failures retained so far.
A hook failure after mutation cannot imply rollback or return effect-free
backpressure into a retryable key path.

User key lists enter the queue once. Consume their key after successful
admission, and preserve the retained input suffix and target-resolution
boundary. Do not run a partially effectful list in the existing synchronous
backpressure retry path. Built-in bindings must preserve command-hook
semantics when migrated to the same representation.

## Execution flow

```mermaid
flowchart LR
    Sources[Configuration sources] --> Definitions[CommandList definitions]
    Keys[Key table assignments] --> Definitions
    Hooks[HookTable assignments] --> Definitions
    Definitions --> Catalog[CommandCatalog preparation]
    Catalog --> Queues[CommandQueue items and CommandContext]
    Queues --> Operations[Typed entity operations]
    Native[Native operation catalog] --> Operations
    Operations --> Entities[Server-owned entities]
    Entities --> Events[Committed HookEvent values]
    Events --> Hooks
    Queues --> Results[Outcomes and diagnostics]
    Results --> Delivery[Client, control, configuration and hook delivery]
```

Keep definitions, preparation, contexts, items, and insertion under
`commands/`. File acquisition and startup policy live under `configuration/`;
hook catalogs, tables, contexts, and delivery live under `hook/`. Entity-owned
hook operations retain one file each. Runtime key assignments stay under
`key_table/`, separate from the immutable startup binding catalog. Transport
adapters translate file and command traffic; bindings translate types and
lifetimes. Neither implements configuration or hook semantics.

Complete file grammar and cwd policy. Add declared command hooks and key
command lists after the source-backed ordering and failure contracts are proven.
Full grammar, environment, cwd,
native hook completion, and post-commit diagnostic contracts remain completion gates.
Extend contexts only when their source, key, format, or hook consumers exist.
