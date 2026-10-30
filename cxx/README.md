# tmux-cxx

A C++23 tmux implementation in development. One C++ daemon owns persistent sessions, shared windows, window memberships, panes, and PTY programs. The Python and Node extensions use the same native `ServerConnection`.

The current implementation supports creating, listing, renaming, and deleting sessions; creating and renaming windows, selecting session-owned window memberships, and linking and unlinking windows; splitting, resizing, selecting, listing, and zooming panes; sending or observing pane bytes and interpreted text; frozen copy-mode navigation and character selection; and creating, listing, reading, deleting, and pasting named or automatic buffers. Each window owns its pane layout, each pane retains its PTY, terminal parser, screen, and bounded history, and the server owns paste buffers independently of panes and clients. Session deletion preserves windows linked into other sessions. Connection disposal preserves sessions. Pane deletion schedules child termination and reaping without blocking other requests.

Stock tmux 3.4 and 3.7 clients can use the declared command subset, including `has-session`, `kill-session`, `new-window`, `rename-window`, `select-window`, `next-window`, `previous-window`, `list-windows`, `list-panes`, `display-message`, `split-window`, `resize-pane`, `select-pane`, `copy-mode`, `send-keys -X`, `send-prefix`, `set-buffer`, `paste-buffer`, `delete-buffer`, and `wait-for`, plus attach, detach, resize, and input. `set-buffer data` creates an automatic buffer; default paste skips named buffers and resolves its optional pane target at execution. Stock `list-buffers`, delete-after, custom separators, raw paste, bracketed paste, and richer copy modes remain open. Ordinary-client redraw composes the visible panes, basic ASCII borders, and the active-pane cursor from copied state. A zoomed window displays one fullscreen pane while retaining every hidden pane and program. Capability-sensitive border glyphs and styles, configurable mode styling, control-mode format subscriptions, and broader command compatibility remain unfinished. A profile-selected C++ adapter can query session names from owned tmux 3.4 and 3.7 servers. The retained terminal component establishes tested parser behavior, not complete terminal fidelity. [GOAL.md](GOAL.md) retains the complete objective; [the implementation plan](docs/implementation.md) tracks its milestones.

Single `-C` clients from tmux 3.4 and 3.7 can submit registered command groups at startup and on later input lines, with matching `%begin`, `%end`, and `%error` guards for each command. Attached control clients can switch sessions, receive selection changes, observe new raw bytes from linked panes, and receive committed session catalog and rename notifications. Attachment and switching establish fresh per-pane output baselines, so earlier raw bytes are not replayed. The adapter bounds command lines, argument count, commands per readiness turn, queued output, pane output, and a 4096-record metadata journal. Echo-disabled `-CC`, `no-output`, `pause-after`, and `wait-exit` are rejected during identification before command effects. Other notifications, pause/continue, control-mode format subscriptions, and control-client gap resynchronization remain unsupported. The named `unattached_control_channel_stays_open` quirk exposes the deliberate user-facing difference from stock tmux: an unattached limited client stays open after its initial command.

## Start and attach with the C++ client

Create an attached session, starting the C++ daemon when needed:

```console
$ _build/dev/tmux-cxx
```

Bare invocation always creates a new session. Default numeric names advance
across named creations, collisions, and failed program creation. Press `C-b d`
to detach; the daemon preserves the session and its shell.

Stock `detach-client [-a] [-s target-session]` also accepts the alias `detach`.
It prefers the invoking attached client, then recent session and client activity.
`-a` detaches other clients; `-s` takes precedence and selects every client in an
exact session name or `$identity`. An absent session does nothing. Every form
requires an attached default client, even when `-s` selects no clients.

A stock detach retains the caller's attachment for already admitted commands.
Repeated detach requests keep the original session name. Later attachment or
session creation preserves its normal effects without cancelling departure.
New keyboard/control input stops; ready commands and continuations drain in
bounded turns before terminal restoration and the departure handshake. A complete
command pass with no progress cancels unresolved waits. Sustained command traffic
from other clients can postpone that pass and therefore postpone departure.
Restoration errors belong to the departing connection; an accepted command does
not promise restored terminal state. Native `detach_client` remains immediate
and reports restoration errors directly. `-t`, `-P`, `-E`, and read-only
attachments remain unsupported.

Create a named session without a terminal, then attach:

```console
$ _build/dev/tmux-cxx \
    new-session -d -s example
```

```console
$ _build/dev/tmux-cxx \
    attach -t example
```

`new` aliases `new-session`; `attach` aliases `attach-session`. Omit `-t` to
prefer an unattached session, then the most recently active session. An already
attached stock client's selection takes precedence.

The default socket is `tmux-cxx-<uid>/default` beneath `TMUX_CXX_TMPDIR`
(default `/tmp`). The daemon creates only that private mode-0700 namespace.
`TMUX` and `TMUX_TMPDIR` do not select an endpoint. A leading `--socket PATH`
selects an explicit endpoint whose parent directory must already exist.
New and attach actions may start the C++ daemon at a missing selected endpoint;
leading `-N` or `--no-start-server` requires an existing server. Native `create`
and `list` actions and binding connections remain connect-only.

The server owns terminal input and rendering. The client forwards resize,
resume, and exit requests, preserves the remote exit status, and restores saved
terminal attributes and descriptor flags. Emergency display cleanup after server loss
is best effort; it does not promise restoration of every terminal mode.

The same attach action works with the declared stock tmux 3.4 and 3.7 servers.
Leading `--profile imsg-16-linux-x86_64` selects 3.4 framing;
`--profile imsg-32-linux-x86_64` selects 3.7 framing and is the default for the
C++ endpoint. Profile selection chooses framing independently of startup
authorization. It does not detect or verify a remote release or retry another
layout. Connection, authentication, and protocol errors from live endpoints
never authorize replacing or restarting them.

The client uses ncurses terminfo standard capabilities. Extended capability
discovery, terminal feature inference, local file-transfer requests, parent
SIGHUP on `detach-client -P`, and shell execution requested by a stock server
remain unsupported. Identification and departure handshakes have 900 ms
bounds; an attached session has no operation timeout. Pending diagnostic output
is bounded to 1 MiB with a 900 ms progress deadline.

## Program exit

A completed program drains its final PTY output before its pane disappears.
Surviving panes reclaim the layout space; an empty shared window loses every
session membership. Empty sessions close, and surviving sessions select their
previous available window. Linked sessions observe the same pane and layout
changes. Retain-on-exit options, respawning, and exit hooks remain open.

Admitted output waits can receive a final match before removal. A wait whose
match cannot arrive reports `closed`; a later request using a removed pane
reports `not_found`. Attached control clients receive queued final raw bytes
before session-closure notifications and `%exit`. These copies use bounded
queues; they do not prove remote receipt or final-screen visibility. Output
budgets rotate among panes so one busy pane cannot strand another's final tail.

When their session ends, ordinary clients restore terminals and exit
successfully with `[exited]`, independently of the program's exit status.
The automatically launched daemon retires after its sessions and connections
end. Explicit `serve` remains available for new requests until stopped.

## Command groups and wait channels

Each client has its own FIFO. The complete submitted group is parsed before
command effects; targets resolve when each command executes. A runtime error
preserves earlier effects and skips that group's remaining commands. Later
submitted lines retain their order. A waiting head suspends only its client;
resumption retires the wait without invoking its command again. Control waits
emit `%end` when registered, so that guard does not prove the wait has finished.
Disconnecting a command client cancels its pending registrations and unstarted
commands, without rolling back effects or unlocking an acquired global lock.

Text accepts single/double quotes, literal backslash escapes, unquoted
semicolon separators, and unquoted token-leading `#` comments. Quoted or escaped
`#` and semicolons remain literal. Comment-only and whitespace lines produce
no commands or guards; an empty control input line detaches. Variables and
tilde remain literal; C/octal escapes and broader configuration syntax are
unimplemented. Packed argv instead splits trailing unescaped semicolons;
leading or consecutive empty clauses reject the group. Groups allow 1000
arguments and 64 KiB; each client queue holds at most 256 commands/errors
and 256 KiB of retained text, including waiting heads and accepted staged
child lists. The byte charge includes typed-request input, inspectable
canonical arguments, and diagnostics.

`wait-for` (`wait`) waits indefinitely; `-S` signals, `-L` acquires a global
lock, and `-U` explicitly unlocks it. Combined flags use `-S`, then `-L`, then
`-U` precedence. Signals wake all current waiters. On an unlocked channel,
one pre-signal satisfies the next wait; two pre-signals clear it. While locked,
the remembered signal persists. Unlock transfers the lock to the oldest
pending lock waiter, or releases it when none remain.

| Native connection API (C++/Python; Node) | Behavior |
|---|---|
| `wait_for_signal`; `waitForSignal` | Consume a remembered signal or await a signal |
| `signal_wait_channel`; `signalWaitChannel` | Wake signal waiters or update the remembered signal |
| `lock_wait_channel`; `lockWaitChannel` | Acquire a global lock or await FIFO transfer |
| `unlock_wait_channel`; `unlockWaitChannel` | Explicitly transfer or release a global lock |

These typed operations use native identities 58–61 and the `wait_channels`
capability. Native wait/lock durations require 1..750 ms and default to 750;
expiry reports `timeout`. Python's synchronous methods block for that wait;
`AsyncServerConnection` and Node use their separate wait worker pools. The
server permits 256 live channels and 256 pending registrations combined.
Names require 1..128 bytes without NUL. Cancelling a contender removes only
its registration; acquired locks remain held until explicit unlock.

Ordinary startup groups containing both printing and attachment reject before
effects, regardless of command order. Groups combining attachment with mutations
or waits remain supported, as does control printing. Attached command output
uses pane view mode. Version-dependent file completion, shell-job commands,
broader command after-hooks, and full configuration parsing remain
open. The command engine supports ordered child-list insertion and the literal
`source-file` subset below.

## Hooks

Native C++, Python, and Node connections can assign, append, replace or remove
indexed members, unset, and inspect supported entity hooks. Explicit owners
distinguish global defaults from session, shared-window, and pane assignments.
Invalid updates preserve the previous assignment.

With an existing daemon selected by `TMUX_CXX_SOCKET`, assign a hook and observe
its completion through a named signal:

```python
import os
import tmux_cxx

with tmux_cxx.ServerConnection(os.environ["TMUX_CXX_SOCKET"]) as server:
    session = server.create_session("hook-example", "/bin/cat")
    owner = tmux_cxx.SessionHooks(session.id)
    server.set_hook(owner, "session-renamed", "wait-for -S hook-example-done")
    server.rename_session(session.id, "hook-renamed")
    server.wait_for_signal("hook-example-done", 500)
    server.unset_hook(owner, "session-renamed")
```

Entity mutation completion reports its primary effect, independently of later
hook execution. Inspection returns local assignments and exact command arguments
as Python `bytes` or Node `Buffer` values. Stock `set-hook` and `show-hooks`
reach the same operations, with explicit scope, sparse indices, and local
inspection. Reports declare atomic failed updates and modern display escaping.
Hooks can suspend on `source-file` acquisition while other clients progress.
Selected bodies survive assignment replacement; closing hooks finish before
automatic daemon exit. As in stock tmux, clientless `wait-for` waits and locks
are rejected; signaling remains available.

`hook_diagnostics()` (`hookDiagnostics()` in Node) copies the server's retained
hook failures and cumulative `discarded` count. Each record has a hook name,
scope, captured subject and candidate target, and a structured `TmuxError`.
Entity subjects retain their event-time identities and names. Command subjects
retain parsed flags, repeated values, and positional arguments as Python `bytes`
or Node `Buffer` values. Explicit firing has its own subject alternative.

The server retains at most 64 failures within 128 KiB of trigger and error
text. Failures exceeding either bound increment `discarded`, which saturates
at `UINT64_MAX`; a later smaller failure may still fit the byte budget.
Reads preserve those records; copied values remain usable after entity deletion
or connection closure. Invalid UTF-8 and control bytes in error text are escaped.
Node exposes identities and the loss count as `bigint`.

Mutation results cover primary effects. Diagnostic reads report failures already
observed at the read boundary; they do not establish hook completion. Use an
explicit signal in a separate hook member to observe progress after another
member fails. Cancellation or connection disposal preserves committed mutations
and their server-owned hook work. Hook failure values conservatively report
possible earlier effects; retrying the mutation can repeat those effects.

`after-rename-session` and `after-rename-window` run after their successful
stock commands, including the `rename` and `renamew` aliases. A window rename
uses its targeted membership for hook lookup and execution without changing
session selection or the caller's command context.
`select-window`, `next-window`, and `previous-window` share
`after-select-window`, including their aliases. The target session supplies
the assignments. Selecting an already-current window preserves the caller's
command context even when another session owns the hook; changed selection
and navigation use the selected membership.

`copy-mode` and `send-keys -X` run `after-copy-mode` and `after-send-keys`
after successful mode operations. Both use the target pane's membership for
hook lookup and execution while preserving the caller's defaults. An explicit
`%pane` selects the most active containing session and its selected or
lowest-index matching window link; omitted targets and offsets preserve the
queued membership. Grouped flags and repeated values use the shared parser;
the last target and repeat count take effect. A present `hook_flag_X` is `1`,
including repeated `-X` flags. tmux 3.4 and 3.7 do not declare an
`after-send-prefix` hook.

`paste-buffer` and `pasteb` run `after-paste-buffer`, including when no automatic
buffer exists. They use the same pane-membership lookup and repeated-flag rules.
A paste waiting for input capacity retains its bytes, pane, parsed arguments,
and selected hook body. Replacing buffers or hooks does not alter that work.
Initial errors select no hook; a selected hook survives a later admission error.
Cancelling the command queue discards its pending paste and hook work.

`resize-pane` runs `after-resize-pane` with the same pane-membership rules.
`select-layout` runs `after-select-layout` for preset selection and `-n`/`-p`
cycling, including successful requests that leave the layout unchanged.
Its explicit `session:index` target retains that membership's active pane;
omission retains the queued pane. Both commands preserve caller context and
parsed flags. Neither baseline declares separate `after-next-layout` or
`after-previous-layout` hooks.

`select-pane` runs `after-select-pane` only when the active pane changes.
Already-active selection preserves caller defaults and inserts no hook.
`split-window` runs `after-split-window` for the created pane. Changed selection
and splitting retain the resolved session membership for both the hook and
later commands, including windows linked into several sessions.

`new-session` and `new-window` run `after-new-session` and `after-new-window`
against the created session or window and its initial pane.
Detached creation preserves caller defaults and attachment. Successful
attachment or window selection updates caller defaults. Grouped flags and
repeated values retain the same hook formats, and local `new-session` uses the
same flag grammar. The CLI preserves every flag occurrence and an omitted
command, so hooks observe the supplied arguments while the server applies defaults.

`bind-key`, `list-keys`, `unbind-key`, `set-buffer`, and `list-sessions` run
their corresponding `after-*` hooks after successful commands, including
successful no-ops. These commands derive the hook target from the selected
attached client or recent session independently of queued caller defaults.
They remain usable without sessions, when no automatic hook is inserted.
Repeated buffer names and listing formats retain all hook flag values while
the last value controls the operation.

`set-option` and `set-hook` run `after-set-option` and `after-set-hook` after
successful assignments. Their command target selects the hook independently
of the changed option or hook table: `-g` may accompany `-t`. Missing optional
targets fall back to queued defaults, attachment, then session activity.
Global assignments remain valid without a session and insert no automatic hook.
Replacing `after-set-hook` uses the newly assigned body; removing it resolves
the remaining inherited assignment. `set-hook -R` runs its automatic after-hook
before the explicitly fired body. Neither baseline declares a separate
`after-set-window-option` hook for `setw`.

Hooks run with an independent command context. Each indexed member keeps its
own failure group; a failed member preserves later members and the caller's
remaining commands. Automatic after-hooks are suppressed within hook bodies.
Native mutations produce entity events without inventing stock command hooks.
Formats expose `hook` plus captured subject fields such as `hook_session_name`
or `hook_window_name`. Command hooks provide normalized `hook_arguments`,
zero-based `hook_argument_N` positionals, last-valued `hook_flag_X`, and ordered
`hook_flag_X_N` values. These facts survive waits, assignment replacement, and
entity deletion; ordinary entity fields still describe the live command target.
`display-message -a` lists present fields. Pane hooks include their captured
window fields under the declared tmux 3.4 adaptation.

Stock renaming expands its replacement format against the targeted session or window.
The hook retains the original expression. The registered rename and window
selection commands accept attached or repeated `-t` values, using the last.
Explicit `set-hook -R` inserts the selected hook members into the caller's
queue, including inside another hook. It supplies `hook` without inventing
entity-event or command-argument fields. Members retain their definitions
across waits and replacement; the caller keeps its own command context.
Assignment flags and body text are ignored, and brackets remain literal parts
of the expanded hook name. Unknown names insert no work. Name expansion retains
resolved target ancestors and attached-client defaults; a failed execution
target separately falls back to the most recent session.
After-hooks for commands outside the registered subset remain unfinished.
See [hook contracts](docs/command_execution.md#hook-delivery-follows-the-mutation-boundary)
for supported events, inheritance, empty states, and storage bounds.

## Source files

`source-file` (`source`) accepts literal paths, `-n` for parse-only validation,
`-q` for missing files, and `-t` for the loaded commands' execution target.
Unattached clients read through stock file-transfer messages, including stdin
with `-`. Attached clients and clientless work read on the server through an
owned C++ helper process. Attached paths currently require absolute names.
Stdin is rejected for attached and control clients.

With an owned daemon selected by `TMUX_CXX_SOCKET`, create and load a file:

```console
$ printf '%s\n' 'set-buffer -b example loaded' > _build/source-example.conf
```

```console
$ _build/fixtures/tmux-3.7/bin/tmux \
    -N \
    -f /dev/null \
    -S "$TMUX_CXX_SOCKET" \
    source-file _build/source-example.conf
```

The complete file is prepared before its commands execute. A preparation error
rejects that file; a runtime error skips later commands assigned to the same
recorded source line. Later file groups and caller commands remain eligible.
File commands
share a target context captured before acquisition. An unresolved pane target
still permits commands that need no target. Nested files run before their caller
continues. Deferred errors use stderr for ordinary clients. Control clients receive
plain read diagnostics and individual `%config-error` records for preparation
causes, without extra command guards. `%end` for sourcing can precede file
acquisition and execution.

Files support literal arguments, quoted newlines, LF continuations, comments,
and CRLF line endings outside quotes. Unsupported environment/home expansion,
assignments, directives, brace command values, escape decoding, globs, and
`-F`/`-v` reject explicitly. Ordinary sourced files reject attachment before
file-command effects because attachment may invalidate later caller output.
Session cwd policy and full grammar remain open.
Read errors currently follow accepted file commands; upstream can report them
while acquisition remains pending. Diagnostic wording is not release-specific.

Limits are 1 MiB acquired bytes per file, 256 commands and 256 KiB decoded
arguments per prepared file, 4096 bytes per filename, 50 nested source levels,
and 16 active or retiring acquisitions per server. Each command retains its
1000-argument/64-KiB bound; queue limits still include parents and caller suffixes.
Each source invocation retains at most 128 KiB of deferred causes. A tmux 3.4
client can report a directory read as empty input where 3.7 reports an IO error;
the server preserves the client's reply.

Cancellation stops observation without proving resource retirement. Readers keep
closing streams and unreaped helpers against their capacity. Successful server
shutdown proves retirement; the existing 700 ms shutdown bound reports failure
when an owned child remains. Reader destruction alone attempts nonblocking
collection and does not establish that proof.

## Startup configuration

Select one startup file explicitly when launching the daemon. Using the file
created above:

```console
$ _build/dev/tmux-cxx serve \
    --socket "$PWD/_build/startup.sock" \
    --config "$PWD/_build/source-example.conf"
```

`--config` requires an absolute path of at most 4096 bytes without NUL or
unsupported glob characters (`*`, `?`, `[`); validation does not open the file.
Omitting it disables startup loading. Default configuration discovery remains
open. A stock client's process option `-f` does not select the daemon's file.

Loading starts once, when the first stock client finishes identification or
the first native request succeeds, including native negotiation. The listener's
`R` readiness byte only establishes socket readiness. File acquisition and
configuration completion follow independently.

The server queue runs startup without an invoking client. Only the initial
stock client's commands wait for the complete startup admission, including
nested files and deferred diagnostics. Later stock clients and native requests
can observe partial state. Native-first startup holds no stock client.
Disconnecting the initial client neither cancels startup nor transfers its
barrier. When an older accepted socket remains unidentified, the named
`first_identified_client_starts_configuration` quirk reports that a later fully
identified client can start loading ahead of it.

`ServerConnection::startup_configuration()` in C++,
`connection.startup_configuration()` in Python, and
`await connection.startupConfiguration()` in Node return a copied
`StartupConfigurationSnapshot`. Native operation 62,
`server.startup_configuration`, requires the `startup_configuration` capability.
The snapshot contains `server_instance` (`serverInstance` in Node), `phase`,
`causes`, and `causes_truncated` (`causesTruncated` in Node). Phases are
`disabled`, `configured`, `running`, and `complete`; Python exposes them through
`StartupConfigurationPhase`. Reads preserve retained causes and do not wait
for completion.

The server retains at most 256 startup causes and 128 KiB of text, including
terminators. Valid UTF-8 stays intact; malformed bytes and ASCII control or
DEL bytes become literal `\xHH` text. Limits apply after escaping, and
`causes_truncated` records discarded causes. Diagnostic escaping leaves the
filename used for IO unchanged. An initial control client receives retained
`%config-error` records before its first command guards; these records do not
change that command's exit status. Ordinary pane error presentation, full
configuration grammar, and broader upstream fidelity remain open.

## Stock reads

`list-windows` (`lsw`) enumerates session-owned memberships, preserving a
shared window's distinct indices. `list-panes` (`lsp`) preserves logical
pane order through layout changes and zoom. Reads preserve server metadata
and selection.

`display-message`, `list-panes`, and `list-windows` run their `after-*` hooks
once after a successful read, including a filtered listing with no rows.
Each hook retains the resolved command target independently of row iteration
and later selection changes. Caller defaults remain unchanged. Even `-a`
listings require a valid target. A missing display target produces empty entity
fields and uses the caller's default or attachment/recent-session fallback for
its hook.

These readers share declared flag parsing. Repeated target, format, and filter
values remain available to hooks; the last value controls the read.

Commands in one group retain an independent default target. Changed selection,
splitting, navigation, selected window creation, and attachment pass their
resulting target to later reads. Already selected panes/windows and detached
creation preserve that default. For `select-pane` and `split-window`, exact
`%pane` targets choose the most active containing session, then its selected
matching window link or lowest matching index. Their omitted targets and
relative pane offsets retain the queued membership.

| Command | Supported flags |
|---|---|
| `list-windows` / `lsw` | `-a`, `-t`, `-F`, `-f` |
| `list-panes` / `lsp` | `-a`, `-s`, `-t`, `-F`, `-f` |
| `display-message` / `display` | `-p`, `-a`, `-l`, `-t`, `-F`, one message |

Set `TMUX_CXX_SOCKET` to a running daemon's owned socket, then inspect
membership-qualified pane identities:

```console
$ tmux \
    -S "$TMUX_CXX_SOCKET" \
    list-panes \
    -a \
    -F '#{session_name}:#{window_index}.#{pane_index} #{pane_id}'
```

`-a` traverses all session memberships; for panes it overrides `-s`.
Explicit targets accept `session:index[.pane_index]`, exact session names or
`$session`, and unambiguous `@window` or `%pane` identities. Omitted targets
prefer a live command default, then the attached session, then the most
recently active session. Ambiguous linked identities require qualification.
Missing display targets produce empty entity context; missing list targets
fail. Patterns, relative targets, and configurable base indices remain open.

Formats use captured session, membership, window, and pane values.
`display-message -a` lists available fields as `name=value`; `-p -l` preserves
literal message text. Fields include names and identities, membership
indices and current/previous flags, attached-client and pane counts, saved
and visible layouts, pane geometry and inclusive edges, history limits,
and completed-program status. Unknown fields expand empty. Supported grammar
includes `##`, `#,`, `#}`, short aliases, nested modern condition/value pairs
with optional fallback, and `==`, `!=`, `&&`, `||`. Substituted names remain
literal. Expression input is bounded to 64 KiB, nesting to 32 fields, and
command output to 1 MiB. Jobs, other modifiers, options/environment lookup,
format subscriptions and nonprinting status messages remain unsupported.
`list-sessions` retains name-only default output; repeated `-F` flags select
the last format and retain every value for its hook.

| Native observation | Ownership and result |
|---|---|
| `window_layout` / `windowLayout` | `WindowLayoutSnapshot`: complete saved layout, visible layout, shared window revision |
| `pane_status` / `paneStatus` | `PaneStatusSnapshot`: primary history size/limit, measured storage bytes, completed-program status, terminal freshness |
| `session_window_selection` / `sessionWindowSelection` | `SessionWindowSelectionSnapshot`: current and optional previous membership, session revision |

These are native operations 55–57. All snapshots carry `server_instance`
(`serverInstance` in Node). Node uses bigints for identities, revisions,
and storage bytes. Previous membership history belongs to each session;
closing its current membership restores a surviving previous selection.
`PaneStatusSnapshot.dead` requires both PTY closure and collected child status;
neither transition alone establishes death.

Two named compatibility adaptations expose deliberate differences.
`pane_history_bytes_use_terminal_storage` measures live libvterm allocation
requests plus retained C++ history-cell capacity, including parser and
primary/alternate screens. It excludes accounting headers, deque storage,
and allocator overhead; stock tmux uses different grid accounting.
`format_line_uses_enumeration_ordinal` follows tmux 3.4's zero-based prefilter
ordinal, reset per session for window lists and per window for pane lists.
Tmux 3.7 returns prefilter counts for those lists. `line` remains absent from
display context. Wire evidence does not identify the remote release.

## Build and check

Run these commands from this directory on Ubuntu 26.04. Bootstrap installs locked tools and language dependencies locally, including the exact tmux 3.4 test package and its isolated libraries. Tests supply those libraries only to that fixture; the C++ server, language hosts, and modern fixture retain their own runtimes. An explicitly supplied stock binary must match the recorded digest.

Building the C++ terminal client requires the host's locked `libncurses-dev`
headers and `libtinfo6` runtime, currently `6.6+20251231-1` on Ubuntu 26.04.

Explicit tool updates resolve current stable releases and pin their sources and checksums in `support/toolchain.lock.toml`. LLVM and its parser bindings move together. npm has its own current stable pin because Node's bundled npm can lag. Python and Node package dependencies retain their separate lockfiles.

[Toolchain support](docs/toolchain.md) records the verified releases,
Python minimum, and upgrade policy. After changing the interpreter or
compiler, refresh the selected CMake preset's cached ABI information.

```console
$ .venv/bin/cmake \
    --fresh \
    --preset dev
```

The modern fixture builds unmodified tmux 3.7 from its locked source archive with the locked Clang. It requires the recorded host Autoconf, Automake, Make, libevent, and ncurses development tools. Reference fixture binaries remain test inputs.

```console
$ python3 support/bootstrap.py \
    --provision \
    --python \
    --node \
    --modern-fixture
```

Configure and build both native extensions with the C++ daemon.

```console
$ _build/tools/just/just configure
```

```console
$ _build/tools/just/just build
```

Run native tests, real-server pytest and Vitest suites, Ruff, ty, Oxc syntax and type-aware lint, TypeScript, formatting, and generated-interface drift checks.
The development test preset runs two isolated CTest entries concurrently.

```console
$ _build/tools/just/just check mid
```

Generate the domain reference at `_build/docs/html/index.html` and the complete
maintainer reference at `_build/docs/html/internal/index.html`. The reader site
groups public types and operations by tmux concept; its navigation and search
exclude anonymous namespaces. Both light and dark themes use the same layout.
The gate also checks compiler-derived callable coverage, Python docstrings,
and JSDoc. Controlled negatives prove missing private and public documentation,
malformed tags/references, filler, duplicated contracts, and excess words fail.

```console
$ _build/tools/just/just docs
```

Run clang-tidy across first-party units, both bindings, and the generated exposure contract. The isolated sanitizer fault probe is excluded because it deliberately leaks and accesses outside an allocation. A controlled division error proves analyzer findings remain fatal; reports retain other diagnostics for review.

The dedicated `analysis` preset runs [target-scoped clang-tidy](https://cmake.org/cmake/help/v4.4/prop_tgt/LANG_CLANG_TIDY.html)
before compiling each required object. Coverage preflight matches every authored
source, generated header cache, and object to its configured analyzer command. The gate builds those
objects without linking products, then checks installed C++ consumer sources.
It replaces prior completion evidence only after these checks succeed.

Analysis, sanitizer, GCC, and C++26 presets enable `TMUX_CXX_PRECOMPILE_HEADERS`
for the server, connection, and native test targets. These private caches
preserve authored-header diagnostics; analysis preflight rejects CMake's default
system-header marker. Analysis cache creation receives the same analyzer and
toolchain dependencies as source objects. Instrumented caches retain the target's
sanitizer and compiler settings. Development, release, independent source builds,
and installed consumers compile without these caches.

Ninja retains successful steps after an interruption. Source, header, compiler
flags, analysis configuration, lock, or tool changes invalidate affected steps.
A timed-out run remains a failure. Native targets disable module scanning because
they use headers; normal header dependency tracking remains enabled.

```console
$ _build/tools/just/just analyze
```

Build the sanitizer preset, then run instrumented native, Python, and Node suites. Controlled memory, overflow, and leak probes must fail even with the documented external-library leak suppressions.

Sanitized targets use `-O1`, including nanobind's runtime and libvterm.
The preset retains debug symbols and assertions, frame pointers, and fatal
ASan/UBSan checks. LLVM recommends optimization for
[ASan runtime performance](https://clang.llvm.org/docs/AddressSanitizer.html#usage).

```console
$ _build/tools/just/just configure sanitize
```

```console
$ _build/tools/just/just build sanitize
```

```console
$ _build/tools/just/just sanitizers
```

Replay the retained protocol and terminal seeds, then run 2000 bounded fuzz iterations per target under ASan/UBSan. Generated corpus files are temporary; failure inputs remain available for diagnosis and regression coverage.

```console
$ _build/tools/just/just fuzz
```

Build and consume the Python sdist/wheel and npm tarball without network or
source-tree fallbacks.

```console
$ _build/tools/just/just package-check
```

Copy authored sources without build state, rebuild both bindings, install the
native package, load both adapters, and run an external C++ consumer.

```console
$ _build/tools/just/just standalone-check
```

Checks preserve source files. Formatting recipes are separate. The locked
`just` lists recipe groups when invoked without arguments. The presets select
locked Clang 23 or the locked Ubuntu 26.04 GCC 15 toolchain. The source
distribution carries the verified libvterm source archive and excludes local
dependency trees; the npm package installs its prebuilt addon without runtime
dependencies. The standalone check rebuilds both bindings and an installed
native consumer without borrowing first-party sources from the working tree.
Current upstream GCC, broader binding lifetimes, and daemon discovery remain open.
The package check installs an sdist-built Python wheel and the npm artifact
into separate consumers, rejects build-tree loader overrides, and runs both
bindings against the wheel's packaged daemon. Its Python and Node Current/LTS
consumer workloads check shared mutations, real shell output,
errors, and session persistence. The transcript is retained in
`_build/reports/packages.log`.

## Key tables

`bind-key`, `unbind-key`, `list-keys`, and `switch-client -T` use the same mutable
server tables as native C++, Python, and Node. Bindings retain complete command
bodies; every key resolves its binding at its position in the client queue.
Replacing or removing a binding preserves bodies already admitted, including
waiting commands. A rejected replacement preserves the previous body and note.

| C++ and Python | Node | Result |
|---|---|---|
| `bind_key(table, key, command_text, note=None)` | `bindKey(table, key, commandText, note?)` | Replace a complete body |
| `unbind_key(table, key)` | `unbindKey(table, key)` | Whether a key existed |
| `remove_key_table(table)` | `removeKeyTable(table)` | Whether a named table existed |
| `key_tables()` | `keyTables()` | Server-qualified typed table snapshots |
| `select_client_key_table(client, table)` | `selectClientKeyTable(client, table)` | Select an existing table for an attached client |

C++ uses `std::nullopt` for an absent note. Python also exposes these methods on
`AsyncServerConnection`; Node returns promises. On an existing Python connection:

```python
connection.bind_key("prefix", "x", "split-window -h", note="Split side by side")
```

Stock syntax accepts `bind-key [-n] [-T table] [-N note] key body...`,
`unbind-key [-an] [-T table] [key]`, `list-keys [-T table]`, and
`switch-client [-c terminal] -T table`. The default is `prefix`; `-n` selects
`root` unless `-T` names another table. A single body argument uses command-text
grammar; multiple arguments use packed tmux argv grammar. Explicit `-c` accepts
attached terminal paths, including their `pts/N` spelling; control-client names
and patterns remain unsupported. Native selection uses a stable `ClientId`.

Individual unbinding never restores a default. An empty custom table loses its
name; clients already selecting it retain that object until their next routing
transition. Recreating the name creates a different object. Whole-table removal
resets clients selecting that exact object to root. Removing root prepares an
empty replacement when needed; startup defaults are seeded only once. Successful
attachment also resets selection. A nonrepeating match resets selection before
its body runs, so a body can select the next table itself.

Interactive misses in prefix, custom, or copy-mode tables retry root and consume
a key that remains unbound. An initial root miss reaches the pane. Mode injection
through `send-prefix` checks only the mode table. Clientless injected bodies keep
their captured client and pane membership separately without claiming another
client's input queue.

Names require 1..128 UTF-8 bytes without NUL; optional notes allow up to 256.
The server bounds named and client-retained tables together to 128 objects,
1024 bindings, 2048 commands, 8192 command names/arguments, and 256 KiB of retained
text charges. A queued key that cannot allocate a routing table reports an error
without blocking later commands that could free capacity.

Keys accept Unicode scalars, named navigation keys, and supported `C-`, `M-`,
and `S-` combinations. Extended character modifiers, repeat timers, `Any`, mouse
routing, note-only updates, quiet unbinding, and listing modifiers remain
unsupported. Read-only attachments remain unsupported; tmux 3.4 and 3.7 differ
in their command and copy-action allowlists.

The `key_inspection_uses_stdout` quirk declares deterministic table/key ordering,
modern escaping and spacing, and stdout for every result size. Stock tmux 3.7
sends singleton results to status and orders some keys differently; 3.4 also
differs in spacing and escaping. Typed snapshots preserve optional notes and
literal command arguments independently of that presentation.

## Window keys

The default prefix is `C-b`. Prefix-`n` and prefix-`p` cycle this session's
window memberships in index order, wrapping at either end. Prefix-`0`
through prefix-`9` select an exact window index. All default bindings queue their
registered commands and retain subsequent input through waiting after-hooks.
Other clients and panes keep progressing. Missing indices preserve selection
and report a bounded status error. Prefix-`c` creates a window. After queued
selection finishes, subsequent
input reaches the selected pane, including bytes received with the command key.

Prefix-`]` pastes the newest automatic buffer into the selected pane. Python
exposes `add_paste_buffer(bytes)`, `paste_buffers()`, and
`paste_top_buffer(pane)`; Node exposes `addPasteBuffer(bytes)`,
`pasteBuffers()`, and `pasteTopBuffer(pane)`. Empty automatic input creates
no buffer. Each buffer holds at most 256 KiB; automatic creation retains the
newest 50 automatic buffers, while named buffers have a separate 50-entry
limit. Replacing an automatic name explicitly converts it to a named buffer.
Paste changes LF separators to CR and otherwise preserves stored bytes.
tmux 3.7's default escaping of unsafe bytes is not implemented; current stock
paste checks cover plain text and shell commands.

`next-window [-t session]` and `previous-window [-t session]` use the same
registered operations as the keys. Python exposes `next_window(session)`
and `previous_window(session)`; Node exposes `nextWindow(session)` and
`previousWindow(session)`. Each returns the session's resulting selection.
Stock commands and default keys report an error when the session has only one
membership; native calls preserve selection without an error. Omitted command
targets use a valid queued context, the invoking client's attached session,
then session activity. `select-window -t :index` and `select-window -t :=index`
use those same session defaults. Alert filters and wider target grammar remain
unsupported.

`resize_pane(pane, PaneResizeDirection.RIGHT, cells=1)` in Python and
`resizePane(pane, "right", cells?)` in Node move a pane border and return its
copied geometry. Directions are left, right, up, and down. The final pane
uses its preceding border; movement clamps at recursive pane minima and
preserves the window size and active pane. A successful nonzero request
clears zoom; a zero cell count preserves zoom and the revision.

Stock `resize-pane`/`resizep` accepts one of `-L`, `-R`, `-U`, or `-D`, an
optional `-t target-pane`, and an optional count in `1..2147483647`.
The count defaults to one. `-x columns` and `-y rows` request absolute sizes, separately
or together, within `1..2147483647`. Zero, percentages, and mixed directional
and absolute forms are rejected before effects. Repeated flags retain their
values for hooks; the last target or dimension value takes effect.
Omitted targets use live queued context, then client attachment, then session
activity. Resizing preserves caller context. Mouse resizing, resize keys, and
layout notifications remain unfinished. The separate zoom form is described
below.

For `split-window`, `select-pane`, `resize-pane`, `copy-mode`, `send-keys -X`, and
`paste-buffer`, `target-pane` accepts an exact `%pane` or `:.+[N]`/`:.-[N]`. Offsets wrap in
logical pane order from the resolved window's current active pane. `N` defaults
to one and must be in `1..2147483647`. Omitted targets retain the queued pane;
an offset uses live active selection even when that pane differs. Malformed,
zero, and oversized offsets are rejected before effects.

`paste-buffer [-b name] [-t target-pane]` preserves the caller's target context
and shared pane selection. Omitting the buffer name selects the newest automatic
buffer. If pane input is full, the stock command retains the selected bytes and
pane until capacity returns. Later buffer replacement or selection changes do
not redirect it. Cancellation discards unadmitted bytes; pane removal or input
closure fails the waiting group. Native paste methods return backpressure
immediately. Successful admission can precede PTY delivery.

`resize_pane_to(pane, columns=30, rows=12)` in Python and
`resizePaneTo(pane, 30, 12)` in Node request pane dimensions in cells and
return accepted geometry. Either dimension may be omitted; at least one
is required. The nearest matching ancestor and recursive minima constrain
each axis, so the accepted dimensions may differ from the request. Width
then height commit together after PTY preparation. Window size, active pane,
linked memberships, and named layout intent survive. Accepted absolute
sizing unzooms the window. An unzoomed request with unchanged geometry
preserves revisions and copy selection.

`select_layout(window, WindowLayoutPreset.TILED)` in Python and
`selectLayout(window, "tiled")` in Node arrange the shared window and return
its copied state. Presets are `even-horizontal`, `even-vertical`,
`main-horizontal`, `main-horizontal-mirrored`, `main-vertical`,
`main-vertical-mirrored`, and `tiled`. Logical pane order, program identities,
active selection, and window links survive rearrangement; preset selection
unzooms the window. Reapplying the same preset and partition to an unzoomed
window preserves the revision. A different preset advances
the window revision even when a singleton's geometry stays unchanged;
its terminal and frozen copy state remain intact.

`next_layout(window)` and `previous_layout(window)` in Python, or
`nextLayout(window)` and `previousLayout(window)` in Node, cycle the seven
presets in the order above. An unselected window starts at `even-horizontal`
when moving forward or `tiled` when moving backward. Manual border resizing
preserves the last named choice; links share it through their window owner.

Stock `select-layout`/`selectl` accepts an exact preset name or `-n`/`-p`,
with optional exact `-t session:index`. `next-layout`/`nextl` and
`previous-layout`/`prevl` accept the same target. Omission uses live queued
context, then client attachment, then session activity. Layout commands
preserve caller context and shared pane selection. Prefix-Space cycles the
attached client's current window. Main layouts use tmux's default main sizes
of 24 rows or 80 columns.
Configurable sizes, name prefixes, saved-layout restoration (`-o`), custom layouts, border
options and control-mode layout notifications remain unfinished. Both tmux 3.4
and 3.7 clients select all seven presets; geometry follows the 3.7 reference.
Tmux 3.4 puts residual space in the last pane of even layouts and secondary
main-layout strips. That older allocation is documented and tested, and is
not reproduced by the C++ window. Its five-preset cycle also omits mirrored
layouts; both client releases use the modern seven-preset cycle here.

## Pane zoom

`toggle_pane_zoom(pane)` in Python and `togglePaneZoom(pane)` in Node
select and expand a pane to the shared window's full size. A second toggle
restores the saved partition and retains the active pane, even when its
request names another valid pane. Singleton windows remain unzoomed.
`window_zoom(window)` and `windowZoom(window)` observe the same window-owned
state through any linked session.

Both operations return `WindowZoomSnapshot`: `server_instance`
(`serverInstance` in Node), `window`, optional `pane`, and `revision`.
An unzoomed window has `None` or `null` for `pane`. Python identities and
revisions are exact integers; Node uses bigints. Native operations 53
(`pane.toggle_zoom`) and 54 (`window.zoom`) require `pane_zoom`; existing
snapshot payloads remain unchanged.

Logical pane order, membership, and program identities survive zoom.
`panes(window)` still returns every pane. The zoomed pane's snapshot and
interpreted screen have full window dimensions; hidden panes retain their
saved rectangles and terminal sizes. Hidden programs continue parsing
output, answering terminal queries, and accepting native input. Window
resizing refits the complete saved partition and fullscreen pane together.

`select_pane(pane, preserve_zoom=True)` and `selectPane(pane, true)` transfer
existing zoom when selecting another pane. The default clears zoom when
selection changes. Selecting the current pane preserves zoom, and the flag
never creates zoom in an unzoomed window. Python
`split_pane(pane, PaneSplitOrientation.LEFT_RIGHT, zoom_new_pane=True)` and
Node `splitPane(pane, "left_right", undefined, true)` create
and select a fullscreen pane even when the source window was unzoomed.
The default split restores the complete partition. These optional flags
require negotiated `pane_zoom` only when true; default requests retain their
existing native payloads. Named layout intent survives these changes.

Prefix-`z` toggles the attached pane through the same operation. Stock forms
are `resize-pane -Z [-t target-pane]`, `select-pane [-Z] [-t target-pane]`, and
`split-window [-h|-v] [-Z] [-t target-pane] [command]`. Omitted pane
targets resolve at execution: live queued membership and pane, then client
attachment, then session activity. Explicit targets accept exact identities or
the relative offsets described above. Zoom cannot be combined with relative or
absolute `resize-pane` sizing. Zoom may change the active pane without replacing
the command context.
Floating panes, layout notifications, and other stock flags remain outside
this subset.

The declared `layout_requests_validate_before_effects` adaptation preserves
zoom, geometry, and selection when arguments are invalid or unsupported;
stock tmux may unzoom before reporting the error. The separate
`zoom_resize_commits_final_geometry` adaptation prepares terminal and copy
state for committed pane sizes. It omits upstream's temporary
unzoom/resize/rezoom sequence, so matching final geometry does not imply
matching terminal reflow, retained history, copy selection, or SIGWINCH
sequences. Recovery can restore sizes after a later failure but cannot
retract signals already delivered to programs.

Large key batches yield between daemon turns. Retained keys resume without
another keystroke; program backpressure waits for queue capacity to return.
Ordinary keys join their client's command queue before choosing a binding or
target. Earlier waiting commands therefore retain their order. Prompt editing
can consume the same retained bytes while its command waits. Rejected key
admission retries when queue capacity returns; a queued key whose command body
cannot fit reports an error and consumes that key without running the body.

## Copy mode

Prefix-`[` freezes the selected pane's captured history and screen. Program
parsing, query replies, and raw output continue behind it. Reentry and detach
preserve the pane mode. Both attached clients share its cursor and selection.
The live window `mode-keys` chooses emacs or vi input and endpoint inclusion;
selection highlighting retains the entry convention.

Arrow keys move; Page Up/Down scroll. Emacs Ctrl-Space begins selection,
Escape cancels, and Ctrl-w/Meta-w copies and cancels. Vi Space begins
selection, `h/j/k/l` moves, Escape clears selection, and Enter copies and
cancels. `q` or Ctrl-c cancels either table. Prefix handling keeps precedence.
The named `copy_keys_store_server_buffer` adaptation stores an automatic
server buffer instead of invoking clipboard, copy-command, or a pipeline.
Prefix-`]` pastes that buffer after cancellation.

Python exposes typed cursor directions, destinations, scroll motions, and
copy dispositions. This example copies the first two cells through an
existing daemon; the session survives connection disposal.

```python
import os
import tmux_cxx

with tmux_cxx.ServerConnection(os.environ["TMUX_CXX_SOCKET"]) as server:
    session = server.create_session("copy-example", "/bin/cat")
    server.set_window_option(session.window, "mode-keys", "emacs")
    server.send_pane_input(session.pane, b"abc\n")
    server.wait_pane_output(session.pane, b"abc\r\n")
    server.enter_copy_mode(session.pane)
    server.move_copy_cursor_to(session.pane, tmux_cxx.CopyCursorDestination.HISTORY_START)
    server.move_copy_cursor_to(session.pane, tmux_cxx.CopyCursorDestination.LINE_START)
    server.begin_copy_selection(session.pane)
    server.move_copy_cursor(session.pane, tmux_cxx.CopyCursorDirection.RIGHT, 2)
    copied = server.copy_selection(session.pane, tmux_cxx.CopySelectionDisposition.CANCEL_MODE)
    assert copied is not None and server.read_paste_buffer(copied.name) == b"ab"
```

Node offers the same operations as promises: `enterCopyMode`,
`moveCopyCursor`, `moveCopyCursorTo`, `scrollCopyMode`, `beginCopySelection`,
`clearCopySelection`, `copySelection`, `cancelCopyMode`, and `copyMode`.
Choices use checked string unions, such as `"right"`, `"line_start"`, and
`"cancel_mode"`; snapshot ownership and revisions use exact integers.

Copy snapshots identify their source through `source`.
Python exposes `ProgramHistorySource | CommandOutputSource`; Node narrows on
`source.kind`, either `"program_history"` or `"command_output"`.
Program sources retain the captured parser revision, history count, alternate
screen, completeness, and history gap. Command sources retain their own parser
revision, completeness, and discarded-prefix evidence. Display freshness belongs
to the pane and remains independent of either parser's revision.
Printed commands submitted through `C-b :` use this command-output backing.

Stock `copy-mode [-t target-pane]` and
`send-keys -X [-N count] [-t target-pane] action` accept the same exact and
relative pane targets. Omitted targets use live queued context, then client
attachment, then session activity. Copy commands preserve that context and shared pane
selection. Actions and counts are validated once; retained definitions select
their pane when executed. Counts are positive; boundary and selection actions
ignore them as stock tmux does. Unsupported syntax fails before changing the
mode. Native movement and scrolling accept zero as a no-op.
Copy defaults to clearing selection; explicit dispositions retain selection
or cancel mode. Failed extraction or buffer admission preserves the mode.

| Action | Supported spellings |
|---|---|
| Relative cursor | `cursor-left`, `cursor-right`, `cursor-up`, `cursor-down` |
| Boundaries | `start-of-line`, `end-of-line`, `history-top`, `history-bottom` |
| Scroll | `scroll-up`, `scroll-down`, `halfpage-up`, `halfpage-down`, `page-up`, `page-down` |
| Selection | `begin-selection`, `clear-selection` |
| Copy | `copy-selection`, `copy-selection-no-clear`, `copy-selection-and-cancel` |
| Exit | `cancel` |

Width changes reflow occupied cells and height changes preserve original
history row widths. Successful size changes clear selection and retain
captured source evidence. Shrinking copy mode retains backing rows and can
move text into scrollback; history navigation keeps it accessible.
A one-column display hides an unfit wide glyph
while retaining it for later growth. Copy extraction is bounded to 256 KiB.
Historical erased-cell high-water marks, original tabs, search, word and
rectangular selection, mouse, custom mode style, and copy-pipe commands
remain unsupported. Terminal key fragments use a fixed 10 ms deadline;
legacy escape-time configuration and terminfo-specific keys remain open.

## Python asyncio operations

`AsyncServerConnection` exposes the same typed domain methods as
`ServerConnection`. Set `TMUX_CXX_SOCKET` to a running C++ daemon; creating
either facade does not start one.

```python
import asyncio
import os

import tmux_cxx


async def main() -> None:
    """Create a persistent session and await its real program output."""
    async with tmux_cxx.AsyncServerConnection(os.environ["TMUX_CXX_SOCKET"]) as connection:
        session = await connection.create_session("async-work", "/bin/cat")
        await connection.send_pane_input(session.pane, b"ready\n")
        print(await connection.wait_pane_output(session.pane, b"ready\r\n", 500))


asyncio.run(main())
```

The facade captures its first running event loop and rejects use on another
loop before admitting work. Defaults are two ordinary request workers, two
waiting workers, and `max_pending=16`. Waiting requests use a separate pool,
leaving ordinary workers available for other requests. Capacity includes queued requests,
active requests, and completed results awaiting loop delivery; excess work
raises `TmuxError` with code `backpressure`.

`timeout_ms` accepts `1..900` and defaults to 900 milliseconds. Each C++
`NativeRequestScope` starts its absolute deadline at admission, including
queue time, negotiation, sending, and receiving. Python schedules work and
delivers completion on the captured loop; C++ retains wire handling,
identity checks, cancellation, and domain behavior.

Task cancellation drains the native worker before raising
`RequestCancelledError`, an `asyncio.CancelledError` subclass with
`operation`, known `server_instance`, and `effects`. Async `TmuxError`
also carries the finalized `effects`; synchronous errors leave it `None`
because their effect status is unmeasured.
Directly awaiting the cancelled task retains that context; asyncio
aggregators may replace it with a plain `CancelledError`.

| `NativeRequestEffects` | Meaning |
|---|---|
| `NONE` | No complete side-effecting request frame was sent; queries remain effect-free. |
| `POSSIBLE` | A complete mutation or program-input frame was sent; its effects may have occurred. |
| `REPORTED_SUCCESS` | The accepted server identity reported successful operation completion. |

Cancellation preserves completed mutations and never retries uncertain
effects. Successful program-input admission does not prove delivery to the
PTY or program. `close()` stops admission and signals owned work;
`await aclose()` drains workers and delivery, including repeated caller
cancellation. Async context exit drains automatically and preserves sessions.

## Node promise operations

`ServerConnection` exposes 56 typed operations and `subscribeSessions()`
as promises. Set `TMUX_CXX_SOCKET` to a running C++ daemon on a socket you
own. Save this example as an `.mjs` file and run it with Node.

```javascript
import tmux from "tmux-cxx";

const socket = process.env.TMUX_CXX_SOCKET;
if (!socket) throw new Error("TMUX_CXX_SOCKET is required");

const connection = new tmux.ServerConnection(socket);
const request = { signal: new AbortController().signal, timeoutMs: 900 };
try {
  const session = await connection.createSession("node-work", "/bin/cat", request);
  await connection.sendPaneInput(session.pane, Buffer.from("ready\n"), request);
  console.log(
    await connection.waitPaneOutput(session.pane, Buffer.from("ready\r\n"), undefined, request),
  );
} finally {
  await connection[Symbol.asyncDispose]();
}
```

`RequestOptions` occupies the final argument after all existing operation
parameters; use `undefined` for omitted positional defaults. `timeoutMs`
accepts `1..900` and includes queue time, negotiation, and native traffic.
JavaScript settlement still waits for the originating event loop.
An already-aborted `signal` rejects before admission. Aborting an admitted
request cancels only its C++ scope and rejects after native retirement.

`ConnectionOptions` sets the default `timeoutMs` and positive unsigned
32-bit integer `maxPending`, `requestWorkers`, and `waitWorkers`. Defaults
are 900 milliseconds, 16 pending requests, and two workers per lane.
Ordinary and waiting requests use independent C++ worker pools.
Capacity includes queued, active, and completed requests awaiting JavaScript
delivery; excess work rejects with `TmuxError.code === "backpressure"`.

`TmuxError.effects` reports `"none"` before a complete side-effecting frame,
`"possible"` after that frame, and `"reported_success"` after an accepted
successful peer reply. Queries remain `"none"`. Cancellation never rolls
back completed effects or retries an uncertain mutation. Program-input
success proves admission, not delivery to the PTY or program.

`close()` stops admission and signals owned requests and observers.
`await closeAsync()` and asynchronous disposal drain native workers and
JavaScript delivery. Both preserve persistent sessions. Promise settlement
returns to the originating Node environment and captured async context.

## Session event streams

Set `TMUX_CXX_SOCKET` to a running C++ server. Python offers the same synchronous stream as C++ plus an asyncio adapter whose cancellation closes only that observer.

```python
import asyncio
import os

import tmux_cxx


async def main() -> None:
    """Observe a session baseline and one subsequent event or recovery gap."""
    async with tmux_cxx.AsyncServerConnection(os.environ["TMUX_CXX_SOCKET"]) as connection:
        stream = await connection.subscribe_sessions()
        async with stream:
            print(stream.initial.sessions)
            print(await stream.next(timeout_ms=500))


asyncio.run(main())
```

Node exposes promise-backed reads and pull-driven async iteration. An
`AbortSignal` closes the stream and rejects with its `Error` reason, or
`AbortError` for other reasons.

```javascript
import tmux from "tmux-cxx";

const socket = process.env.TMUX_CXX_SOCKET;
if (!socket) throw new Error("TMUX_CXX_SOCKET is required");

const connection = new tmux.ServerConnection(socket);
const stream = await connection.subscribeSessions();
try {
  console.log(stream.initial.sessions);
  console.log(await stream.next({ timeoutMs: 500 }));
} finally {
  await stream[Symbol.asyncDispose]();
  await connection.closeAsync();
}
```

Each Node stream read starts a fresh C++ request scope and consumes the
connection's bounded waiting lane. Subscription creation does not
limit stream lifetime. Disposal cancels an admitted read and waits for
its delivery before releasing the observer; sibling observers survive.

## Architecture

`src/server/`, `src/session/`, `src/window/`, `src/window_link/`, `src/pane/`, and `src/client/` follow tmux ownership. `WindowLink` owns a session's window index; the shared `Window` owns its layout, complete pane order, and optional zoom target with its saved partition. Client composition uses visible geometry; pane queries retain hidden membership. Public snapshots contain copied values and expose no entity pointers.

Each operation declares its request, result, native identity, effects, and required capabilities. Stock command descriptions declare every operation their execution may invoke. Startup checks entity registrations against the generated public operation catalog, then consumes the registry into immutable runtime lookup before opening sockets. Missing identities, changed descriptions, or undeclared capabilities/effects stop startup. Registered stock commands parse their own options and resolve targets at execution. Typed default key bindings declare their table, normalized key, canonical command, and literal arguments. Startup parses each definition once and freezes the retained commands into `DefaultKeyBindingCatalog`. `ServerKeyTables` seeds mutable `KeyTable` objects from those defaults and accounts for client-retained objects. Matched keys enter the shared command queue, preserving targets, waiting continuations, and after-hooks. Entity-local CLI adapters own their argument decoding, invocation, and usage synopsis; `main.cpp` selects the process role and invokes the immutable action catalog. The event loop handles readiness and operation-owned continuations.

Stock command descriptions also own canonical syntax and support notes. The
frozen command catalog retains one description per canonical command; aliases
share its execution identity. Accepted-client reports enumerate those
descriptions and the registered interactive key bindings. Shared format, target,
copy, and paste limits remain beside their component owners. Profiles and codecs
own wire rules; policy owns release, mode, and adaptation declarations. Attachment
rebuilds the report from the same catalogs while preserving adaptations recorded
on the client.

`protocol/native/` owns framing and version/capability negotiation. `connection/` owns native request sockets, admission, pinned server identity, and request-local cancellation/deadlines/effect observations. Entity-local connection adapters encode each operation through the same scoped invocation boundary. Python and Node translate values, errors, bytes, and scheduling; C++ owns tmux validation and behavior. All production inputs remain independent of the surrounding read-only C tmux tree.

Native protocol version 2 carries the tagged copy-source schema. Rebuild native
controllers and the daemon together; version-1 peers fail negotiation before
operation effects. Stock tmux protocol profiles remain independent.

`PaneCopyMode` owns navigation and an optional `PaneCommandOutput` parser under
one cancellation lifetime. Command output never enters the program parser, raw
PTY stream, or program-input queue. Its parser retains entry geometry while the
copy view reflows independently; later geometry-sensitive command escapes still
use those entry dimensions. Appends map positions through surviving parser rows,
view reflow, and bounded prefix eviction. Collapsed wrap boundaries resolve to
the same visible position. Overwritten text has no content identity. Successful
resize retains the established behavior of clearing selection.

`observe_sessions`/`observeSessions` returns copied sessions and the first committed event after that atomic snapshot. `read_session_events`/`readSessionEvents` reads retained changes immediately; `wait_session_events`/`waitSessionEvents` waits for at most 750 milliseconds and returns an empty batch at its deadline. Native replies must retain the pinned server owner and continue the requested sequence exactly. The 4,096-record journal reports a gap after discarded history.

`subscribe_sessions`/`subscribeSessions` creates a `SessionEventStream` that owns that baseline, its cursor, buffered records, cancellation, and gap recovery. A discarded prefix produces one `SessionEventGap` with a replacement atomic observation, then later reads continue from its cursor. C++ and Python expose bounded synchronous `next` calls; Python also provides `subscribe_sessions_async`, asynchronous iteration, and task-cancellation cleanup while releasing the GIL during native waits. Node exposes promise-based `next`, a pull-driven `AsyncIterable`, `AbortSignal` cancellation, and asynchronous disposal without blocking the JavaScript thread. One stream admits one read at a time. Callback delivery, reconnection, and resumable cursors remain open.

`AcceptedClientProtocol` retains tmux wire state for one accepted client; the server event loop owns its socket and the server model owns the corresponding `Client`. A closed variant gives identification, running command groups and output, terminal attachment/detachment, control mode, control-output draining, and transport closing exclusive state and ownership. `commands/` owns text grammar, prepared `CommandList` values, and client and server `CommandQueue` instances. `wait_channel/` owns server-global signals, locks, registrations, and their typed operations. `protocol/tmux/control/` owns the bounded control channel, guarded result blocks, shared server command numbering, `SelectedSessionOutputFeed`, and `SessionNotificationFeed`. Raw pane offsets and committed metadata cursors remain separate observer-owned baselines. `StockCommandExchange` retains the shorter one-command reverse wire state used by `StockServerConnection`. Shared tmux codecs and profile declarations contain no role lifecycle. Reverse operations remain entity-local and typed; raw stock argv exchange is private to their adapters.

`terminal/` owns retained libvterm state independently of PTYs and client rendering. `ClientViewRefresh` selects and queues current-state window redraws; `ClientTerminalRouting` applies descriptor readiness; `ClientKeyInput` retains each client's active key table and bounded undecided input; `ClientTerminal` owns delivery and restoration. Input reaches the selected pane only after key-table lookup. `set-option -g prefix|prefix2 value` changes inherited defaults; `set-option -t target prefix|prefix2 value` changes one resolved session through the same typed operation. Supported values are `None`, one ASCII byte, and `C-a` through `C-z`. The prefix table binds `C-b` to send the configured primary prefix, `"`/`%` to split, `z` to toggle zoom, `d` to detach, and `o` to select the next pane. It consumes unmatched prefix-table input as tmux does. Accepted key commands retain subsequent input through PTY backpressure and waiting after-hooks; effect-free admission pressure preserves the unaccepted key. `read_pane_text`/`readPaneText` returns copied UTF-8 rows, server/pane ownership, parser freshness, and input status. `send_pane_input`/`sendPaneInput` admits at most 64 KiB per request into a bounded ordered queue; completion can precede delivery. Terminal replies retain stream order through partial PTY writes. See [ownership and observation limits](docs/design.md).

`ClientPrompt` owns a bounded UTF-8 edit and copied command targets;
`PromptHistory` retains accepted lines for all clients. `ClientStatus` owns
editing and feedback; move-only `PromptEdit` leases cancel their matching editor
without retaining client pointers. `OpenClientPrompt` validates the ordinary
terminal and retains its exact command root. `ClientActionCatalog` describes
typed client actions; command and key catalogs validate their declared dependencies.
Literal prompt/message rendering uses the parser's cell widths and preserves
pane redraws while status is visible.

Press `C-b :`, type `display-message -p '#{session_name}'`, and press Enter.
Printed results open the pane's command-output view; `q` returns to the program.
Escape or `C-c` cancels editing. Only the default `command-prompt` form is
supported; flags and templates are rejected before opening an editor.
Retained keys wait until the prompt's originating command group and inserted
commands finish, including waits. Other clients and panes keep progressing.
Parse errors appear on the terminal that supplied the edit and preserve the
originating caller's remaining commands, even when its queue is full.

`paste_buffer/` owns the server-global `PasteBufferStore` and one typed file per operation. Names require valid UTF-8 without control bytes and at most 128 bytes. Each buffer holds at most 256 KiB, with separate 50-entry limits for named and automatic buffers. Automatic creation evicts only the oldest automatic buffer; default paste skips named entries. Pasting maps line feed to carriage return and admits the complete request through the pane's existing program-input queue; it does not make the buffer pane-owned or consume it.

`create_window`/`createWindow` creates a PTY-backed window at an explicit unused session index and returns its first `WindowLinkSnapshot`. It preserves current selection. `select_window`/`selectWindow` takes a membership identity and returns its owning session with the selected window and pane. Re-selecting the current membership leaves its revision unchanged. Selection applies the most recently attached or resized ordinary client's dimensions before committing; a failed resize preserves selection.

With `TMUX_CXX_SOCKET` pointing at a running C++ server, create and select a second window. Closing the connection preserves the session and its programs.

```python
import os

import tmux_cxx

with tmux_cxx.ServerConnection(os.environ["TMUX_CXX_SOCKET"]) as connection:
    session = connection.create_session("work")
    membership = connection.create_window(session.id, 1, "build")
    window = connection.rename_window(membership.window, "build:test")
    selected = connection.select_window(membership.id)
    connection.set_window_option(None, "mode-keys", "vi")
    connection.set_window_option(window.id, "mode-keys", "emacs")
    options = connection.window_options(window.id)
    print(window.name, selected.window, selected.pane)
    print(options.mode_keys)
```

Window names are nonempty UTF-8, use at most 128 bytes, and contain no ASCII
controls or DEL. Colons and periods are allowed in explicit names. Renaming
changes the shared window; memberships and session selections retain their identities.

Stock `new-window [-d] [-t session[:index]] [-n literal-name] [--] [command]`
creates and selects a window. Omitted indices use the first free index from zero.
An omitted target uses a valid queued target, the invoking client's session,
then the most recently active session. `-d` preserves both selection and the
caller's queued target. In an attached terminal, `C-b c` creates and selects a
window running `/bin/sh`; following keyboard input reaches its new pane.

Creation measures the invoking ordinary terminal, otherwise the destination
session's latest active ordinary terminal, before spawning. Without an offer it
uses 24 rows by 80 columns. Creation and immediate selection use the same captured
size. A selection failure preserves the created window and program; its command
key is consumed so retry cannot create a second window.

Omitted names follow tmux 3.7's escaped literal-argument display heuristic:
`/bin/sh` becomes `sh`, and `exec /bin/cat` becomes `cat`. This does not parse shell
syntax or track later process names. The inherited heuristic replaces colons and
periods and trims trailing non-ASCII bytes (`café` becomes `caf`). Invalid or
oversized derived names reject before creation. Programs keep the existing
`/bin/sh -c` policy and daemon working directory; pane-cwd, session environment,
and default-shell policies remain open.

Stock `select-window -t session:index`, its current-session forms above, and
`rename-window -t session:index name` resolve memberships at execution.
Renaming expands supported formats against its target; both commands declare
their supported after-hooks. Automatic renaming, broader flags,
window-selection and rename notifications, and interactive rename prompts
remain open.

Session names must be valid UTF-8 and satisfy the documented name bounds. Shared server validation rejects malformed names before creation or rename effects. Program commands and raw pane traffic retain their byte representation.

`mode-keys` belongs to the shared window. Existing and newly created windows
inherit live global defaults until a local assignment pins their value;
linked sessions observe the same override. `window_options(None)` reads
global defaults; a window identity reads its effective values. Snapshots
include server ownership and metadata revision. Python returns
`WindowModeKeys.EMACS` or `VI`; Node returns `"emacs"` or `"vi"` from
`windowOptions`, and `setWindowOption` returns a promise. Startup defaults
follow tmux's `VISUAL`, then `EDITOR`, basename matching.

Stock `set-option`/`set` selects the option's declared scope. `-w` forces
window scope; `set-window-option`/`setw` also requires window definitions.
Assignments require `-g` or one explicit `-t` target. Window targets use
`session:index`. Grouped flags, attached values, and repeated targets use the
shared command parser; the last target selects execution. `-g` selects global
storage independently of an optional command target used by after-hooks.
Only session `prefix`/`prefix2` and window `mode-keys` are implemented.
Unset, implicit targets, and stock option listing remain open.

Stock `has-session` (alias `has`) and `kill-session` require an explicit
`-t` exact session name or `$id`. Dollar targets resolve numeric identities,
including leading zeros, without falling back to names. A successful query
has empty output; a missing session returns an error. Deletion preserves
windows linked into another session and restores selected ordinary clients.
Previously attached ordinary and control clients exit when their session is
destroyed. The named control-channel adaptation applies to initially unattached
clients.
Implicit targets, extra operands, and `-a`/`-C`/`-g` deletion forms remain
unsupported and are rejected before effects. Session destruction disconnects
an unusable client terminal and continues removing the session; explicit detach
still reports terminal restoration errors.

## Compatibility evidence

The shared-server integration test creates a PTY-backed session through the C++ CLI, mutates it through Python and Node, and inspects that same state with an unmodified tmux 3.4 client. It also exercises bytes, errors, and persistence after disposal.

Separate real-client tests cover detached named creation, listing, renaming, global and targeted prefix assignment, pane splitting and selection, named-buffer storage/paste/deletion, multi-pane redraw, attachment, resize, active-pane traffic, detachment, natural program exit, and registered command groups with unmodified tmux 3.4 and 3.7 binaries. Control cases also cover no-replay attachment, session switching, linked-pane output, session rename/catalog notifications, final-output draining, and exit after selected-session removal. Queue cases cover waits, cancellation, stdout/stderr delivery, preflight rejection, and errors that discard only the remainder of their group. The stock adapter detects the clients' distinct imsg layouts from descriptor markers. It retains unknown release evidence because both layouts use protocol integer 8.

Reverse-role tests select a declared profile before connecting, obtain release evidence from the connected server through `#{version}`, and query typed session names. Both mismatched profile pairs are rejected before the same owned server accepts the correct pair. This establishes a narrow command-mode subset, not general command execution.

Complete key decoding, configurable tables and bindings, repeat handling, additional modes, broader control grammar and notifications, pause/continue, control-mode format subscriptions, older release subsets, and language-visible reverse compatibility reports remain open.

See [documentation policy](docs/documentation.md), [source provenance](docs/attribution.md), and [verification progress](docs/progress.md).
