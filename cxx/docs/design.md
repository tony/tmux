# Server architecture

The implementation separates persistent tmux entities, request connections, and wire protocols. C++ owns behavior; nanobind and Node-API adapt the shared `ServerConnection`. The full product and compatibility requirements remain in [GOAL.md](../GOAL.md).

## Entities and ownership

`Server::State` owns maps of `Session`, `Window`, `WindowLink`, `Pane`, `PaneProgram`, and `Client` objects, server-global option tables, the ordered `PasteBuffer` collection, and `WaitChannelStore`. Each `Session` owns its local option overrides and inherits missing session options from the server table. Session and window identities are allocated without reuse during the server lifetime.

`SessionEventJournal` retains at most 4096 committed facts without becoming authoritative state. Session operations append entity-local `SessionCreatedEvent`, `SessionRenamedEvent`, and `SessionClosedEvent` values only after mutation commits. `SessionEventCursor` qualifies the next record by server lifetime; discarded history returns `observation_gap` rather than fabricated continuity.

A `Session` owns indexed memberships and its selected membership. A `WindowLink` connects that session index to a shared `Window`. The window owns its pane-partition tree and panes and records all retaining memberships. Removing one membership preserves the window; removing its final membership releases its panes. Public `SessionSnapshot`, `WindowSnapshot`, and `WindowLinkSnapshot` values survive deletion.

`RenameWindow` resolves a shared window identity and returns its copied state. It preserves every membership and session selection; an unchanged name preserves the revision. Creation and renaming share nonempty UTF-8 names bounded to 128 bytes without ASCII controls or DEL. The registered `rename-window`/`renamew` adapter resolves an explicit session index and expands its replacement format at execution. Its `after-rename-window` hook uses that membership without changing the caller's target. Shared mutations capture `window-renamed` events. Ongoing automatic naming and interactive rename bindings remain unsupported.

`WindowLayout` owns left-right and top-bottom partition cells with one-cell borders and derived `PaneGeometry` leaves. Split and resize algorithms operate on a candidate tree before the window adopts it. Resizing preserves recursive pane minima and distributes same-axis cells in stable round-robin order. The selected size may clamp above a smaller client offer. `LatestClientWindowSize` applies the declared `latest` policy to the complete layout, resizes every pane PTY and terminal, and invalidates every attached client viewing that window. Other tmux size policies remain open.

`Window::pane_order` retains tmux's logical pane list independently of
geometric traversal. Splitting inserts after its logical target, and pane
listing and next-pane selection use that list. `SelectLayout` builds one of
seven named partition trees from the list; mirrors move the main pane while
retaining logical order. A typed immutable preset catalog supplies exact
names to stock and Node adapters. Candidate dimensions are bounded before
any PTY resize; geometry, size, and revision commit after size acceptance.
`Window::last_layout_preset` stores successful named intent independently of
geometry or saved custom-layout state. `NextLayout` and `PreviousLayout`
advance through the immutable preset catalog and reuse `SelectLayout`.
Changing only preset intent advances the window revision without resizing
PTYs or clearing copy state. The same preset and tree is a no-op; manual
border resizing preserves intent. Main layouts use default size options.

`ResizePane` moves the nearest border along the requested axis without changing
the outer window size or active pane. A final child uses its preceding border.
Ordered sibling donors clamp movement at recursive minima. Zero movement,
an absent border, and exhausted donors preserve the revision. Splitting,
client-driven sizing, and manual resizing share validation of all affected
terminal states before changing sizes. A later failure attempts every prior
PTY/model size and reports failed restoration; terminal-state changes,
SIGWINCH, and program redraws that already occurred remain observable.

`ResizePaneTo` supplies optional columns and rows with at least one positive
dimension. `WindowLayout` validates both before changing its candidate,
then sizes the promoted child of the closest matching ancestor, columns
before rows. Final-child movement reverses the border direction. Relative
and absolute resizing share donor transfer and minima. The pane boundary
prepares PTY/copy resizing before adopting the complete layout once; absent
axes and unchanged geometry preserve metadata and copy state. Named preset
intent remains window-owned and unchanged.

A pane owns its PTY, program-input queue, terminal state, and raw-output retention. `PaneProgram` owns its direct child and pidfd separately. Pane removal closes the PTY and requests HUP. The server keeps child ownership until nonblocking reaping completes, escalating to KILL after 250 milliseconds. Explicit shutdown has a 700-millisecond bound and reports a child that outlives it. A child also receives KILL if its owning daemon dies. External collection relinquishes child ownership without inventing an exit status. Callers must leave child reaping and process-group signaling to the server.

`PaneExit` captures a completed program's final raw-output tail before graph
retirement. Reaping remains independent. Bounded PTY draining treats an empty
read after direct-child completion as the boundary even when a descendant
holds the slave. Native waiters resume before removal; subscribed control
feeds copy through that tail into bounded channels. Feed budgets rotate among
panes. Publication requires copied bytes, without waiting for remote receipt.
`WindowLayout::remove` prepares survivor geometry before shared graph changes.
A `ClientDeparture` distinguishes explicit detach from session destruction.
Client-local restoration errors disconnect only that client; a shared-state
retirement error currently stops the daemon with a failure status.

A `PasteBuffer` owns its name, arbitrary bytes, automatic classification, and storage revision. The server's `PasteBufferStore` outlives panes and clients. Names require valid UTF-8 without control bytes and at most 128 bytes. Each buffer holds at most 256 KiB. Automatic creation allocates collision-free `bufferN` names and evicts only the oldest automatic entry beyond 50; explicitly named buffers have a separate 50-entry limit. Creation and named replacement become newest. Default paste skips named entries and succeeds without input when no automatic entry exists, after checking the live pane and its input admission. Pasting retains stored bytes, maps line feeds to carriage returns, and atomically admits the result through the pane's existing queue.

`PanePaste` owns one converted byte snapshot and its server-qualified pane
identity. Native operations attempt admission immediately; a stock command
retains this move-only value through backpressure. Resumption validates the
original destination without borrowing buffer or pane storage across turns.
Successful admission consumes the value. Cancellation drops unadmitted bytes;
missing panes and closed input terminate the wait. Each command queue can
retain one such snapshot, bounded independently of its admitted command text.

`TerminalState` retains the libvterm parser, primary/alternate screens, cursor, rendition, and bounded history across output chunks. One UTF-8 decoder owns continuation; designated GL character sets map decoded ASCII, including after malformed bytes, independently of chunk boundaries. It owns copied snapshots and 64-KiB-bounded terminal replies. All access is serialized; C callbacks contain exceptions. A callback failure marks observations incomplete and stops later parser mutation. The default program terminal has 24 rows and 80 columns. Storage permits at most 16384 cells, 512 rows/columns, and 1000 history lines; reflow is disabled. `ClientView` composes every pane interior, basic ASCII layout borders, and the active-pane cursor from copied window state and outer-terminal dimensions. `ClientViewRefresh` decides when to compose and accepts redraw bytes into `ClientTerminal`; `ClientTerminalRouting` separately applies descriptor readiness and routes input to the selected pane. Additional modes, size policies, and capability-sensitive borders and output remain open.

`ClientPrompt` owns a 64 KiB UTF-8 command, a scalar-boundary byte cursor,
client-local history position, and copied `CommandContext`. It edits without
resolving entities or executing commands. Acceptance records history once before
later command parsing; cancellation preserves history. `Server::State` owns
`PromptHistory`, bounded to 100 accepted lines and 1 MiB of text. Recall returns
owned copies; recording skips consecutive duplicates. Navigation uses the live
newest-first entries. Down at the newest position clears the edit. Navigation clamps a stale
recall depth after another client causes eviction.

`PromptClientSelection` prefers an invoking ordinary terminal, then client
activity within the most recently active session, then eligible clients across
sessions. It rejects a stale invoking identity. `ClientActivity` records accepted
keys, attachment, and resumption independently of mutation revisions; resizing
does not change this ordering. Selection requires an identified, active terminal
attached to a live session. Environment and TTY inference remain unsupported.

`Client` owns `ClientStatus`, which retains its prompt, a 4 KiB literal message,
and one lifetime-wide status revision. Messages overlay prompts; opening a
prompt clears the message. A move-only `PromptEdit` lease owns one completion
and weakly observes the status lifetime. Dropping it closes only its matching
editor; an older lease cannot close a replacement. Acceptance/cancellation
clears the editor and transfers one typed decision. Explicit closure or owner
destruction invalidates pending leases. Duplicate opening preserves the active
editor and returns no new lease. `OpenClientPrompt` validates live ordinary
attachment and a pending command root before opening. `ClientKeyInput` retains
that root across editor disposal; another unfinished root cannot replace it.
The default prefix-colon binding admits the registered command and observes its
root before opening. Editing receives normalized keys while that command waits;
after submission, suffix keys remain held until its caller and descendants
retire. Queued opening, acceptance, and retirement use existing daemon readiness.
Incomplete editor keys retain their decoder deadline without advertising runnable
input. A pending root without an editor suppresses input routing readiness and
key deadlines. Descriptor reads continue within the retained input capacity.
Detachment closes the editor and discards retained terminal input.
Ordinary attachment loss stops command advancement before further effects or
output; the protocol cancels that client's queue and completes its departure
handshake. An external prompt's invoking queue receives the editor's closure
error independently of the editing terminal's normal departure.
`ClientStatusLine` clips whole glyphs using the locked parser's cell-width table.
It displays C0/DEL controls with caret notation and C1 controls as `<XX>`, gives
leading combining marks a blank base, and keeps the cursor visible even at 1×1.
Prompt text is never interpreted as terminal commands or tmux formats. Editing
preserves scalar boundaries; it does not promise grapheme-cluster editing.

`ClientActionCatalog` borrows static descriptions from typed client actions and
validates their identities and effects during construction. Command prerequisites
may reference these actions or native operations. Default key bindings declare
a canonical registered command and literal arguments. Startup rejects missing
commands, alias spellings, malformed arguments, and duplicate table/key pairs.
It retains each parsed definition for fresh queue executions; command-owned
prerequisites remain authoritative.

`ClientView` overlays status on the last physical row without resizing panes.
Ordinary pane presentation freezes while status is active; window or viewport
changes force a complete redraw. Row-only admission records status freshness
without consuming hidden pane revisions. Dismissal redraws current pane state.
Composition does not advance admission state; `ClientViewRefresh` records it
only after `ClientTerminal` accepts the bytes. The daemon advances command
queues before composing redraws, so opening a prompt does not require another
key to become visible. Printed results reach the selected pane's view; errors
use client status. External command clients retain ordinary stdout/stderr for
submitted command results while parse feedback goes to the editing terminal.

`ClientKeyInput` retains one attached client's selected table object and at most
64 KiB of undecided terminal input. Prefixes can cross descriptor reads without
leaking into pane input. The construction-only `KeyBindingRegistry` validates
default declarations and freezes their retained command definitions into
`DefaultKeyBindingCatalog`. `ServerKeyTables` seeds those defaults once and owns
the current table names. Each mutable `key_table::KeyTable` retains immutable
command bodies; lookup admits the selected body through `ClientCommandQueue`.
Replacement and removal preserve bodies already admitted. Removing the last
custom binding drops its name without invalidating client selections; reusing
that name creates a distinct object. Whole-table removal resets only clients
selecting the removed object. Named and client-retained objects share storage
bounds. Commands resolve omitted targets from their queued context, preserving
literal arguments without fabricated targets.

The effective `prefix` and `prefix2` take precedence in the selected pane table.
An unmatched prefix, custom, or mode-table key retries `root`, then is consumed.
A nonrepeating match resets selection before its body runs, allowing
`switch-client -T` inside that body to select the next table. A matched key
holds suffix input until its command root, inserted mode commands, and waiting
after-hooks finish. Copy-mode send-prefix inserts the matched command body
into the same queue without interactive fallback. Clientless insertion captures
an effective client separately from raw-input ownership and pane membership.
Default detach requests departure and preserves
ready command tails through the normal lifecycle handshake.

Effect-free admission pressure preserves the key and prefix state. Ordered
insertion failure consumes the key because its own waiting head would prevent
capacity recovery. Accepted commands own their continuations, so waiting does
not repeat creation or delivered input. After root completion, routing resolves
current membership, pane mode, and input capacity before consuming suffix bytes.
Configurable tables, repeat timers, `Any`, and additional modes remain open.

Each `ClientKeyInput` retains a 64-decision allowance for one daemon turn, shared across selection and input-capacity changes. Prefix transitions, matched bindings, and passthrough segments consume it. Exhaustion preserves bytes and table state; `ClientTerminalRoute::key_routing_deferred` schedules another turn without descriptor readiness. A rejected admission consumes no decision and does not request that continuation. Program backpressure instead waits for queue capacity from PTY progress.

Client admission capacity distinguishes a permanently closed program from an
accepting queue with no space. Temporary backpressure retains unbound input.
Permanent closure discards only unbound program spans, charging the same
routing allowance, so later prefix controls remain reachable. Native input
operations still return `closed`; observed PTY EOF retains terminal state.

`PaneProgramInput` admits requests atomically into a 256-KiB queue and retains write remainders across writable readiness. `Pane::advance_pty_io` owns separate 64-KiB read/write allowances shared across all nested flushes in one servicing pass. Operations admit input without writing outside that pass. Earlier terminal replies must enter the queue before later user input or output parsing. PTY failure or output EOF closes input admission. Delivery failures retain undelivered bytes and report that a delivered prefix may have taken effect. Accepted input can remain pending after operation completion.

`TerminalHistorySnapshot` copies retained primary rows followed by the active visible screen, preserving each row's original width and whether it continues its predecessor. A discarded predecessor remains visible through `history_gap`; alternate-screen capture excludes primary history. Capture does not advance parsing or drain terminal replies. Generated external hooks preserve row metadata before libvterm moves it; the terminal's private C++ callback context owns the retained copies.

`PaneScreenSnapshot` carries the pane's displayed cells, cursor, dimensions, completeness, and display revision. Client composition consumes this value rather than the program parser snapshot. A pane displays either the live program screen or its owned frozen `CopyMode`. Display revisions combine the selected source revision with committed mode changes; program output behind a mode leaves display freshness unchanged. Cancellation restores the current program and advances display freshness.

`PaneTextSnapshot` carries server/pane ownership, a terminal parser/resize revision, screen dimensions, cursor, UTF-8 rows, history gaps, and input status. Its revision differs from server metadata revisions. Wide-cell continuations add no text spaces. The snapshot omits rendition and client composition. Its `complete` flag describes callback processing, not full VT compatibility. Terminal history and screen text cannot recover discarded raw bytes.

Raw pane bytes, retained terminal state, composed client views, queued redraws, and delivered prefixes are separate representations with separate owners and revisions. `ClientView::record_queued_redraw` advances only after `ClientTerminal` accepts the bytes; queue acceptance does not prove write completion, downstream parsing, presentation, or observation. Reattachment composes current retained state and does not claim historical replay. Client composition must not mutate pane terminal state.

## Operations and connections

Entity-local operation files implement typed requests and results. `OperationRegistry::add<Operation>()` verifies its constrained contract. Startup rejects duplicate identities, undeclared capabilities/effects, and missing or changed public descriptions before consuming the registry into an `OperationCatalog` and opening sockets. Runtime protocol code can receive only that immutable catalog. The catalog validates complete decoding before execution. A waiting operation owns a move-only continuation and deadline, allowing other connections to progress.

Stock commands have a separate typed registry. Descriptions declare aliases,
every required native operation, attachment transitions, and output behavior.
Startup freezes validated registrations into `CommandCatalog`.
`CommandCatalog::prepare` owns each typed request and its one-shot execution;
`CommandList` prepares the complete submitted group before command effects.
Target resolution stays at execution, allowing earlier commands to create or
select a later target. Ordinary startup preflight rejects any group containing
both printing and attachment before effects, regardless of order. Typed
metadata drives this check; attachment with mutations or waits remains supported.
Control printing uses its existing delivery path. Attached printed results use
`ClientCommandOutput` and the selected pane's independent command-output backing.
Version-dependent file completion remains open.

`commands/command_text.*` owns the bounded text lexer. Quotes and literal
backslash escapes preserve arguments; unquoted semicolons separate commands.
Token-leading unquoted/unescaped `#` starts a comment. Whitespace/comment-only
submissions are empty no-op lists; bare empty control lines detach at the
channel boundary. Text permits repeated trailing separators but requires an
initial command. Packed argv has its own trailing-semicolon rule and rejects
empty clauses. Variables, tilde, and C/octal escapes are not expanded. Groups
allow 1000 arguments and 64 KiB of input/arguments; each client queue permits
256 commands or ordered errors and 256 KiB of retained arguments/error text.

After-hook commands declare their flag syntax beside the typed adapter.
`CommandArguments` owns the parsed flags and positionals shared by request
construction and hook inspection; `CommandDefinition` separately preserves
entered argv for inspection. Format fields remain owned by their hook subject
or entity catalog, with dynamic argument field names materialized on discovery.

Each `Client` owns its `CommandQueue` groups in FIFO order.
`ClientCommandQueue` resolves a live client for each access; protocols do not
retain entity pointers. Parsing errors enter the same FIFO without changing
earlier submissions. Execution errors preserve prior effects and remove only
the current group's suffix. A fired wait owns `PendingCommand`; continuation
completion retires its head without repeating execution or another control
guard. `%begin`/`%end` surround initial waiting admission, not eventual
readiness. Other client queues, native requests, and PTYs continue to progress.
Queue disposal releases waiting ownership and unstarted requests; it cannot
undo committed effects. Broader command hooks, shell jobs, full configuration
grammar, and broader options remain open.

Inserted command lists and sourced-file diagnostics retain the caller's
completion root. Accepted children execute before its suffix; sourced-file
diagnostics do not prune that suffix. `CommandCompletion` observes this
root independently of earlier or later submissions. It allocates a shared
value only when observed and retains no queue, client, or server. `finished`
means every item retired, including failed or pruned commands; `cancelled`
means queue clearing discarded unfinished work. Both require serialized server
access and neither promises success or rollback. Prompt input uses this exact
root even when an external client or server-owned queue originated the command.
A prompt parse error is shown directly on the editing client's status when the
continuation resumes; the originating command completes normally. No additional
queue slot is needed, and an external command client does not falsely fail.

`WaitChannelStore` owns named signal and global-lock bits, with FIFO signal and
lock registrations. `WaitChannelWait` owns one registration and completion,
weakly observes the store lifetime, and has an optional steady deadline.
Polling and disposal use the server's serialized access. Expiry or cancellation
removes only that pending registration; acquired locks remain global until
explicit unlock. Shutdown invalidates the store, so outstanding C++ waits
report `closed` safely. Empty unlocked/unwoken channels are reclaimed without
changing later signal or lock transitions.

Signals wake all current signal waiters. An unlocked channel remembers one
pre-signal; a second removes that remembered state. A locked channel retains
its woken bit until removal becomes possible. Unlock transfers acquisition to
the oldest pending locker, or releases the global lock. `WaitForCommand`
adapts `wait-for`/`wait` with upstream `-S`, then `-L`, then `-U` precedence.
`WaitForSignal`, `SignalWaitChannel`, `LockWaitChannel`, and `UnlockWaitChannel`
declare native identities 58–61, mutation effects, and `wait_channels`.
Wait/lock return typed `WaitChannelWait`; native adapters retain it in
`PendingReply`, and stock execution retains it in `PendingCommand`.
The kernel contains no wire bytes or blocking threads. Native waits require
1..750 ms, defaulting to 750; stock waits are indefinite. The store permits
256 channels and 256 pending registrations, with names of 1..128 bytes without
NUL. All operations validate before channel changes.

Format fields use immutable `FormatFieldCatalog<Owner>` declarations under
`session/`, `window_link/`, `window/`, and `pane/`. Getter types determine
value metadata; constant evaluation rejects duplicate or empty spellings.
Only field lookup erases invocation types. `TmuxFormat` compiles bounded
grammar before enumeration, including empty listings. `FormatTargets`
captures session memberships and attached-client context; each row owns
its snapshots, so substituted text is never reparsed. Window membership
selection remains session-owned, while layout, zoom, and pane selection
remain shared-window facts. Registered stock read commands declare all nine
queries they use; transports contain no read-command branches.

`NextWindow` and `PreviousWindow` own session-local index traversal and wrapping. Both resolve current membership at execution and reuse `SelectWindow` for mutation and sizing. Stock aliases and prefix keys reach those registered operations through the command queue; language methods invoke the same operations. The core uses indexed membership lookup without materializing the session's complete window list. Stock window navigation and direct selection declare `after-select-window` beside their adapters. Assignment lookup and hook execution context remain separate, preserving selection no-ops. Alert filters, implicit command targets, the last-window command, and selection notifications remain unsupported.

Each typed default binding lives beside its entity operation and declares a table, normalized key, canonical command, and arguments. `KeyBindingRegistry` prepares each definition through the stock-command catalog before publishing `DefaultKeyBindingCatalog`. Mutable table operations live under `key_table/operations/`; client table selection belongs to `client/operations/`. Stock commands and both bindings share those operations and copied snapshots. The terminal routing loop contains no operation-specific branches. A rejected admission may preserve a key only before effects; table-capacity errors cannot wait behind their own queued key.

Process CLI actions use a smaller startup registry and immutable `ActionCatalog` at the executable boundary. `CreateSessionCliAction` and `ListSessionsCliAction` live beside their session operations, own argument decoding and output, and call `ServerConnection`. Their descriptions also own the usage synopsis. `main.cpp` retains daemon-startup parsing and process-role selection without naming individual tmux operations. Duplicate, late, empty, and unknown action registrations fail before a server request.

`ServerConnection` separates entity-local operation adapters, connection admission/identity, and native frame exchange. `NativeRequestTransport` derives the private endpoint and owns connect, readiness, send, and receive work for one bounded request; it uses the native framing codec without moving socket ownership into the protocol. The first request negotiates the protocol version, payload bound, available operation identities, effects, and required capabilities. Negotiation and execution share one 900-millisecond absolute deadline. Requests reject missing operations and incompatible declarations before effects. Replies pin server identity, including failures; a replacement daemon rejects the old connection before mutation. Closing admission preserves sessions; admitted work can still finish.

`NativeRequestScope` owns one submission's stop source, absolute deadline,
and conservative effect observation. A request-local `ServerConnection`
view shares the channel's negotiation and identity while retaining that
scope. Closing the view cancels its scope; closing the ordinary facade
closes channel admission. Transport cancellation interrupts only the
request's socket. Scoped deadlines start before scheduling and apply to
every send attempt as well as readiness waits. Handshake ownership uses
RAII so failures and exceptions release negotiation and wake siblings.

Effects become `possible` after a complete side-effecting frame is sent,
and `reported_success` only after the peer's successful reply passes
operation and server-identity checks. Queries remain `none`. These are
client observations, not rollback or PTY-delivery guarantees. Version-one
wire errors retain their original fields; language adapters attach local
effect observations after native completion drains.

`SessionObservation` establishes one atomic session-snapshot and next-event boundary. `ReadSessionEvents` copies the retained suffix immediately; `WaitSessionEvents` owns a bounded pending reply without blocking other server connections. Their native adapters reject a reply whose envelope owner, cursor owner, first sequence, record continuity, or following cursor disagrees with the request. The observer owns each returned cursor. The journal remains bounded derived evidence rather than authoritative server state.

`SessionEventStream` owns one observation cursor, unread records from its current batch, and a cancellation scope on the shared `NativeServerChannel`. Closing the stream interrupts an admitted receive without closing the persistent server or rolling back effects. A discarded journal prefix yields `SessionEventGap` with a replacement `SessionObservation`; the stream adopts that observation's cursor before another read. It serializes cursor consumption. Callback delivery, reconnection, and resumable cursor persistence remain separate work.

Protocol types name their actual lifetime. `AcceptedClientProtocol` retains identification, mode, one-shot command output, terminal attachment, control-mode, and detach wire state for one accepted client while the server event loop owns its socket and the server model owns the corresponding `Client`. Its closed variant gives identifying, awaiting one-shot command, awaiting control startup command, one-shot output, attached terminal, active control mode, draining control output, detaching terminal, and closing transport phases exclusive data. A client cannot re-enter command admission after attachment.

`protocol/tmux/control/` follows the control protocol itself. `control::Channel` owns the transferred input/output descriptors, their nonblocking flags, partial lines, ordered output, and capacity bounds. `control::CommandSequence` owns server-wide guard numbering; `CommandOrigin` and `CommandOutcome` replace boolean protocol switches. `SessionNotificationFeed` translates committed session events from its metadata cursor. `SelectedSessionOutputFeed` owns the selected-session relationship and one raw-output cursor per linked pane. Attachment establishes current tail positions instead of replaying historical raw bytes. Command-result guards acknowledge immediate command handling only. Later pane effects, terminal-state convergence, client composition, and presentation need separate evidence. `StockCommandExchange` retains the shorter reverse state for exactly one outbound command. `StockServerConnection` owns endpoint policy, release evidence, and fresh per-command sockets. Neutral tmux profiles, message contracts, and codecs are shared; role state and lifecycle are not.

Reverse adapters follow the same entity hierarchy as native operations. `ListStockServerSessionNames` owns its fixed command construction, bounded parsing, and registration description under `session/operations/`. The session component adds it through `register_session_stock_server_operations`; the connection composition root consumes the registry into a `StockServerOperationCatalog`. Compatibility reports derive command spellings from that immutable catalog. Raw stock argv exchange remains private, so callers cannot route undeclared effects through a query operation.

The shared reply codec validates server-instance representation, declared error classifications, UTF-8 failure text, and complete error payloads before identity pinning. Successful payloads remain owned bytes for entity-specific decoding. Malformed server metadata produces a protocol failure instead of a fabricated tmux classification.

Public live handles, entity generations, resumable streams, and complete protocol reports remain open. Internal pane-output and session-event cursors are owner-qualified. Oversized encoded arguments return `TmuxError` with operation and observed server context.

## Bindings and documentation

Both bindings link the same C++ connection library. Python releases the GIL for native work and materializes objects after reacquisition. `AsyncServerConnection` supplies explicit typed coroutines generated from compiled signatures. `AsyncRequestScheduler` bounds admitted work through captured-loop delivery and owns separate ordinary and waiting pools. The exposure description's `may_wait` classification is compile-checked against `OperationDescription::execution`; typed waiting results need not contain protocol bytes. This metadata selects binding workers without changing native version-one schemas. Python retains typed results in request-local closures rather than a heterogeneous result table. `AsyncSessionEventStream` shares bounded scheduling, rejects overlapping reads, preserves the C++ cursor, and closes its observer after cancelled work drains. Each read owns a fresh request scope; subscription creation does not impose a lifetime deadline on the stream. Explicit async closure drains native completion and joins workers outside the event loop. Legacy synchronous connections retain their asynchronous subscription convenience through the same scheduler.

Node's `ServerConnection` uses binding-local `NodeRequestScheduler` C++
workers for ordinary and waiting requests. Generated
`NodeOperationContract<Operation>` supplies positional arity, result types,
and compile-checked wait classification. Each admission owns the shared
native scope; capacity remains occupied through JavaScript delivery.
`RequestOptions` supplies caller cancellation and the admission-time
deadline. Session streams serialize cursor consumption and create a fresh
scope for each read. Closing cancels local work; `closeAsync()` and async
disposal drain workers and delivery while preserving server entities.

Workers retain C++ state. Environment-thread delivery retains the receiver,
captured async context, and promise resolver references. `NodePromise`
owns `Promise.withResolvers()` values and releases their references during
environment teardown. `NodeConnectionState` precreates one Node-API
control work item and registers an asynchronous cleanup hook before
admission. Closure or environment termination queues that control work to
join native workers and retire delivery outside the JavaScript thread;
unavailable environments discard results and release retained ownership.
The session stream supplies pull-driven async iteration and disposable
`events.addAbortListener` cancellation. Identities and revisions use bigint;
raw bytes remain Buffers. Shared C++ retains window-index and timeout
constraints. The Node-API build requires complete C++ callback exception
translation, with a controlled compile failure proving the requirement.

`api/exposure.toml` maps named operations and snapshot fields to language interfaces. A shared generator emits C++ assertions and a public catalog borrowing entity-owned descriptions; it requires neither language extension runtime. The installed connection archive contains this catalog. Assertions verify identities, request fields, connection signatures, and value fields. Nanobind inspects the built module for Python stubs. Node declarations and runtime Python briefs use canonical C++ documentation.

Doxygen 1.18 generates HTML/XML with strict warnings and brief-only contracts permitted. Its bundled Clang parser cannot parse the required `std::expected` usage. Doxygen's parser therefore provides navigation; locked Clang 23 supplies callable coverage using actual compiler flags. The inventory includes private functions, operators, templates, callbacks, lambdas, and the compiled exposure file; generated contents participate in cache invalidation. It rejects authored files omitted from compilation. Separate executable entrypoints retain separate coverage even when Clang assigns them the same function identity.

## Compatibility boundaries

`TmuxProtocolProfile` declares the two source-backed Linux x86_64 imsg layouts, frame bounds, descriptor markers, and mandatory version mask. `StockProfileDetector` reports incomplete, matched, ambiguous, or unknown framing evidence. A descriptor marker selects the layout; ordinary headers do not identify it. Detection admits at most 64 KiB before selection, and stock identification expires after 250 milliseconds.

`TmuxCompatibilityPolicy` separates framing from role/mode support. `StockConnectionCompatibility` retains the selected profile, release evidence or uncertainty, support tier, capability fidelity, registered spellings, active quirks, and limitations. A wire match never establishes a release or complete baseline. Accepted-client identification accumulates flag evidence so a later frame cannot erase an admission constraint, and flags cannot change after completion. The current control subset admits single `-C`; it rejects echo-disabled `-CC`, `no-output`, `pause-after`, and `wait-exit` before effects. Reports declare attachment, notification, buffering, and recovery limits, including connection closure after a metadata observation gap.

A one-shot stock command awaiting its output-stream acknowledgement rejects a second command before that command's effects. Control mode uses its descriptor channel only after the packed startup command completes. Its shared guard counter, 64-KiB line and readiness budgets, 1000-argument limit, 128-command turn limit, and 1-MiB output bound are explicit adapter policy.

Stock tmux 3.4 and 3.7 close an unattached control client after the initial command. The limited C++ subset deliberately keeps that channel open so a later registered command can attach or perform another supported action. Compatibility reports expose this fidelity-changing behavior as `unattached_control_channel_stays_open`; callers can distinguish it from stock behavior.

The stock paste-buffer subset accepts `set-buffer [-b name] [--] data` and `paste-buffer [-b name] [-t target-pane]`. Omitting `-b` selects automatic creation or default paste. `delete-buffer` still requires an explicit name. Native buffer enumeration exposes copied metadata; stock `list-buffers`, delete-after, custom separators, raw paste, and bracketed paste remain unsupported and are named in compatibility reports.

Paste preserves bytes except for LF-to-CR separators. The tmux 3.7 default
paste command additionally escapes unsafe bytes through `utf8_stravisx`;
that transformation is unsupported. Current stock-client paste evidence
covers plain text and shell commands, not arbitrary-byte equivalence.

Ordinary interactive clients use the effective global and session `prefix` and `prefix2` values to enter the prefix table. `set-option -g` assigns inherited defaults; `set-option -t target` assigns one session override after live target resolution. Those session options accept the declared single-byte key subset. The cross-scope command selects definitions from the immutable session or window catalog; `-w` forces window scope. Unset and implicit current-session forms remain unsupported. The initial prefix table contains `C-b` send-prefix, quote and percent split, `d` detach, `o` next-pane, `[` copy mode, `]` default paste, `n`/`p` window navigation, Space layout cycling, digit window indices, and `c` window creation. Missing indices preserve selection and attachment and report a bounded client error. Window creation and immediate selection share one captured size offer. A matched prefix is retained across reads, an unmatched prefix-table key is consumed after root lookup, effect-free backpressure preserves the table and key for retry, pane targets resolve from current layout state, and detach restores the terminal while preserving the session.

`Window` owns local `mode-keys` overrides and inherits live server-owned
global window defaults. A local assignment pins its value even when equal
to the inherited value; repeated local assignments preserve revision.
Global changes revise only windows whose effective value changes. Linked
sessions share the same window table. Startup chooses vi when the selected
`VISUAL` (otherwise `EDITOR`) basename contains the case-sensitive `vi`
substring; a present empty `VISUAL` still takes precedence.

`SetWindowOption` and `ReadWindowOptions` own native identities 39 and 40.
C++, Python, and Node use the same typed global-or-window target. Copied
`WindowOptionsSnapshot` values contain server ownership, an optional window
identity, effective `WindowModeKeys`, and metadata revision. Absent window
identity denotes global defaults; their revision is the current server
metadata sequence. Window snapshots use the window's most recent revision.
Native adapters reject mismatched ownership, targets, unknown enum values,
malformed presence flags, and trailing bytes. Stock `set-window-option` and
`set-option -w` share parsing and the same mutation operation. Only
`mode-keys` is a supported window option; stock listing, unset, implicit
targets remain open.

`CopyMode` owns frozen backing, a cursor, character selection, and a viewport.
The nine pane operations expose typed movement, boundary destinations,
scrolling, selection, copying, cancellation, and owned observation values.
`CopyModeCommandDescription` associates exact stock action names with typed
request factories; counted and uncounted factories have distinct signatures.
The immutable action catalog derives native dependencies for startup
validation. Native transports and the daemon contain no action-name dispatch.

The decoder recognizes bounded UTF-8, CSI, SS3, and Meta keys while retaining
their original byte spans. One 10 ms first-fragment deadline joins existing
poll readiness; fragments do not extend it. Completed backpressured keys
advertise no deadline. Copy tables retry root on a miss and consume a final miss. Prefix handling
retains precedence, and mode changes re-resolve the pane before a retained
suffix reaches the program. Permanent action failures consume their key and
retain the attachment. `ClientStatus` keeps the latest bounded error while
`ClientViewRefresh` waits for queued view bytes to drain. Invalid UTF-8 bytes
become question marks; controls remain literal display data. The first key of
a later routing turn dismisses old feedback; errors raised during one burst
remain visible after that burst. No separate terminal error buffer competes
with the prompt's status row.

Copy resize prepares all backing candidates before PTY effects, then commits
after the complete layout mutation succeeds, including split-program creation.
Width changes reflow occupied cells; height changes preserve original history
row widths. Both clear selection and clip the cursor using live window keys.
Restoring terminal dimensions cannot undo a program's observed resize signal.

`copy_keys_store_server_buffer` declares the default copy-pipe key adaptation:
emacs Ctrl-w/Meta-w and vi Enter/Ctrl-j create an automatic server buffer and
cancel mode. They invoke no clipboard, external command, or pipeline.
Explicit stock copy-pipe commands remain unsupported. Search, word/rectangle
selection, mouse, configurable mode styling, historical erased-cell high-water
marks, and original tabs remain fidelity limits.

Real unmodified tmux 3.4 and 3.7 clients exercise the declared command subset, including global and targeted prefix assignment, plus guarded control commands, control attachment and switching, no-replay raw pane output, session rename/catalog notifications, and the current interactive multi-pane redraw, selection, attach, resize, input, output, detach, and terminal-restoration path against the C++ daemon. The reverse adapter selects the profile explicitly, obtains release evidence from the connected server, and lists session names through one typed operation. Real mismatched-profile cases fail without stopping the owned server. Full interactive behavior, broader control grammar and notifications, pause/continue, control-mode format subscriptions, older named subsets, broader reverse operations, and language-visible reverse reports remain open. tmux 3.4 remains the first complete-baseline target.

The default build uses Clang 23 with host libstdc++ consistently. The locked libc++ lacks the required `std::move_only_function` facility. Both bindings remain enabled by default. The Linux sanitizer preset instruments native targets, both bindings, nanobind's runtime, and libvterm with ASan/UBSan; recoverable sanitizer reports are disabled. Extension hosts preload the matching shared runtime. Fixtures keep that injection out of unrelated shell programs. Two narrow leak suppressions cover Node OpenSSL initialization and Vitest's external Rolldown DSO, independently reproduced without our addon. First-party memory faults, arithmetic overflow, and leaks remain fatal through controlled probes. Protocol, terminal, and compiled-format fuzz targets retain bounded regression inputs and run with leak, address, and undefined-behavior detection active.

The `gcc` preset selects the locked Ubuntu 26.04 GCC 15.2 toolchain for both
bindings and the configured native, Python, Node Current, and Node LTS tests. Its
libstdc++ and libgcc runtime files match the Ubuntu 26.04 host files byte for
byte. Current upstream GCC remains an open gate.

Native install checks consume the exported server target and its installed
terminal dependency with locked Clang 23. Python wheel and npm-tarball
consumer checks exercise the real server. The Python sdist carries the
digest-verified libvterm archive, excludes local dependency trees, rebuilds a
wheel offline, and installs it in a
fresh environment. The prebuilt npm artifact declares no runtime dependency
on its build-only `node-addon-api` headers and installs from an empty cache.
The standalone source gate copies no build state or dependency tree, restores
the locked Node development dependencies offline, builds both bindings,
installs the native package, loads both adapters, and runs an external C++
consumer. Broader binding-lifetime instrumentation, daemon discovery, and
current upstream GCC remain open. [Toolchain support](toolchain.md) describes
the current Ubuntu, language-runtime, and dependency boundaries.
