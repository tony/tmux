# Command definitions, contexts, and queue ownership

Reusable definitions, fresh prepared requests, and admission-owned client and
target contexts are implemented. Stable queue items, insertion, configuration,
and hooks remain pending.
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
| `CommandQueueItem` | One owned prepared command, pending continuation, or queue callback with stable execution identity |
| `CommandGroupId` | The failure group assigned to a definition; retained when that definition is invoked again |
| `CommandQueueItemId` | One execution's resource and insertion identity; distinct from failure grouping |
| `HookCatalog` | Immutable supported hook names, scopes, and trigger declarations |
| `HookTable` | One owner's mutable, inherited numeric hook assignments containing command definitions |
| `HookEvent` | Copied event facts and candidate target identities awaiting ordered delivery |

`CommandList` shares immutable `CommandDefinition` storage. Registration parses
each value-owned request once; a const-qualified C++23 factory copies that
request into each move-owned `PreparedCommand`. Copies of a list retain its
failure group. Separately parsed lists receive distinct groups, even for
identical text. The current literal grammar produces one group per list;
configuration grammar and stored hook assignments are not yet implemented.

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

Use stable owned queue items, with a private insertion anchor valid only while
an item executes or resumes. Collect requested insertions and apply them after
that call returns. Validate capacity and acquire child ownership before queue
mutation; leave the parent and its suffix intact when admission fails.

For a sourced list or hook, insertion orders the running parent, inserted
commands, then its original suffix. A suspended parent remains ahead of its
inserted children until it resumes. Reentrant queue advancement and a retained
public iterator are forbidden. A list of owned items is the initial container
choice; changing it requires evidence that identities and ordering survive.

Failure groups are definition identities. Upstream removes later matching
items throughout the queue, including later uses of the same stored group.
Do not replace that behavior with per-invocation failure IDs. Execution IDs
still distinguish independent ownership and cancellation. Queue callbacks and
parse diagnostics must remain distinct from commands: a parse-error callback
is not a `command-error` hook trigger.

Resource bounds apply to inserted items, contexts, retained argument bytes,
callbacks, pending file reads, and stored definitions. Preserve the present
per-client bounds during the refactor. Establish explicit server and stored
command bounds before exposing new products. Callback work needs concrete
configuration completion and event delivery roles, rather than fake public
commands or a general workflow executor.

## Server work uses the same engine

The server owns a command queue for startup configuration and event delivery;
clients own their current queues. The daemon advances both through shared
scheduling without command-name branches. Socket readiness, initial-client
configuration completion, source-file acquisition, and command execution have
separate completion points.

A `source-file` invocation waits for acquisition, inserts loaded groups, then
releases its head. Waiting for its descendants while retaining that head would
deadlock. Its later diagnostics can set the ordinary client's exit status
without converting every asynchronous read or parse error into failure of the
caller's group. Runtime errors skip the failing logical line's suffix; a file
parse error prevents all commands from that file. Later caller work follows
the measured continuation rules.

File acquisition is an owned readiness service. Stock file-transfer messages
belong to the protocol adapter; filename selection and command semantics
belong to configuration. Preserve invoking cwd and client/server route choices.
Startup file selection belongs to daemon startup because a stock client's
process option `-f` never appears in its command message. Environment
assignments have parse-time effects; a failed parse cannot promise rollback.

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
    Catalog --> Queues[CommandQueueItem and CommandContext]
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

Next implement stable items and deferred insertion, extending contexts only
when their source, key, format, or hook consumers exist.
Preserve existing command and binding behavior throughout. Then add
server-owned scheduling and file acquisition, followed by source-file
and startup loading. Add owner hook tables, shared event capture, declared
command hooks, and key command lists after the source-backed ordering and
failure contracts are proven. Full grammar, environment, cwd, native hook
completion, and post-commit diagnostic contracts remain completion gates.
