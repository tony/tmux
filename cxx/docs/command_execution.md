# Command definitions, contexts, and queue ownership

Reusable definitions, fresh prepared requests, admission-owned contexts, stable
queue items, deferred insertion, and bounded literal source-file execution are
implemented, including server-owned startup configuration. Full grammar and
hooks remain pending.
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
| `CommandContext` | One admission's optional invoking client and complete default target; future consumers add source, key, format, and hook state |
| `CommandQueue::Admission` | One execution's context, input source, and completion ownership |
| `CommandQueue::Item` | One stable owned prepared command with its continuation, or one ordered diagnostic |
| `CommandGroupId` | The failure group assigned to a definition; retained when that definition is invoked again |
| `CommandQueue::Turn` | One execution turn's privately prepared child batches |
| `HookCatalog` | Immutable supported hook names, scopes, and trigger declarations |
| `HookTable` | One owner's mutable, inherited numeric hook assignments containing command definitions |
| `HookEvent` | Copied event facts and candidate target identities awaiting ordered delivery |

`CommandList` shares immutable `CommandDefinition` storage. Registration parses
each value-owned request once; a const-qualified C++23 factory copies that
request into each move-owned `PreparedCommand`. Copies of a list retain its
failure group. Separately parsed lists receive distinct groups, even for
identical text. Control text and packed arguments produce one group per list.
Configuration entries retain their own physical source lines and failure groups,
with one shared immutable filename. `group_id()` returns zero for mixed groups;
queue admission uses each entry's group. Stored hook assignments remain pending.

Definitions retain neither parser arguments nor catalog storage. Queue admission
prepares the entire list before publishing ownership or accounting. Repeated
admissions and cancellation preserve the definition. Mutable requests and
continuations remain exclusively owned by each execution; shared ownership
applies only to immutable definition lifetime.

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
attachment or a sole session. Explicit missing targets retain their errors.
Defaults do not rewrite observed window or pane selection flags.

Stock adapters update command defaults at their successful selection boundaries.
Changed pane/window selection, splitting, navigation, selected window creation,
and attachment carry their resulting targets into suffix commands. Already
selected panes/windows and detached creation preserve the independent default.
The native operations retain their entity contracts. For a bare pane identity,
the invoking client's containing session takes priority; otherwise a sole
containing session supplies membership. Ambiguous linked membership does not
reject the pane mutation: it clears the command default after success. Upstream
activity-based session selection remains open; queue defaults and mutation
revisions must not impersonate activity evidence.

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

`CommandInvocation::insert` prepares a whole child list with a separately owned
context. Invocation access exists only during execution or resumption.
Accepted batches publish in request order after that call returns, before head
retirement or failure-group removal. Failed admission leaves the parent, suffix,
and earlier accepted batches intact. Direct catalog invocations have no queue
insertion route.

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

The existing 256-item and 256-KiB text limits include waiting heads and accepted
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
completion uses admission retirement; hook event delivery remains planned.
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

Suppress automatic command hooks in hook contexts. Explicit `set-hook -R`
retains its separate insertion route. Event suppression separately
depends on whether the server queue is currently executing a no-hooks item;
client-queue hook mutations may still produce later event notifications.
Preserve those routes rather than introducing one global recursion switch.

Native queries remain queries. Native entity mutations produce domain events;
they do not fabricate a stock compound command or its argument formats.
Explicit command execution can invoke command after-hooks. Before adding
public APIs, specify whether native completion covers only primary effects
or also a hook chain, and how users observe hook completion and diagnostics.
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

Complete file grammar and cwd policy. Add owner hook tables, shared event
capture, declared command hooks, and key command lists after the source-backed
ordering and failure contracts are proven. Full grammar, environment, cwd,
native hook completion, and post-commit diagnostic contracts remain completion gates.
Extend contexts only when their source, key, format, or hook consumers exist.
