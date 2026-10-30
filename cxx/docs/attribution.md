# Source provenance

The surrounding read-only upstream tmux tree started at immutable revision
`d1fedcc9a0e98dbad57f92f923db46c6f4b6e893`. It is not a build dependency.

Entity hook capture and notification ordering reference `cmd-find.c`,
`notify.c`, `session.c`, `window.c`, `spawn.c`, `layout.c`, `layout-set.c`,
`cmd-select-layout.c`, `resize.c`, and `server-fn.c` at tmux 3.7 revision
`81f88f8517c9fc5371b56cf117530c6b477c96ac`. Real tmux 3.4 and 3.7 probes
confirm repeated rename, preset, clamped resize, split/zoom, and copy-mode
notification sequences. The C++ implementation retains its documented
natural-exit policy for a surviving zoom target; that difference also affects
layout notifications. Source files remain read-only references.

`src/protocol/tmux/imsg_codec.hpp` translates wire values and structures from upstream tmux 3.4,
commit `9ae69c3795ab5ef6b4d760f6398cd9281151f632`, original paths
`tmux-protocol.h` and `compat/imsg.h`. The copyright and permission notice is
preserved in the derived header. The selected imsg layout is specific to
that upstream release; protocol integer 8 alone does not identify it.

`include/tmux_cxx/protocol/tmux/protocol_profile.hpp` and the dual-layout codec additionally reference tmux 3.7, immutable commit `81f88f8517c9fc5371b56cf117530c6b477c96ac`, original paths `compat/imsg.h` and `compat/imsg.c`. The descriptor marker's copyright and permission notice is preserved in the profile header. Version masking follows `proc.c` in both recorded releases; control flags follow their `tmux.h` declarations. The independent C++ codecs use validated host-order words and copied metadata.

The tmux 3.7 reference fixture is built only during explicit provisioning from its locked source archive. Its binary, generated source, and producer record remain under `_build/`; it is not linked or invoked by the production engine or bindings.

`stock_client_identification` and `interactive_client_protocol` independently
implement the identification, stream, and attachment contracts in `client.c`,
`file.c`, and `tmux.h` at both pinned releases above. `client/terminfo.cpp`
reads ncurses standard capability names as raw `name=value` strings, following
`tty-term.c`'s wire contract. The process adapter uses POSIX descriptors and
Linux signal readiness; it neither invokes upstream tmux nor links its code.
Emergency display restoration omits terminfo padding delays and remains best
effort. Normal restoration remains the server's responsibility.

`src/protocol/tmux/imsg_codec.cpp` and the stock stream response handling in `src/protocol/tmux/accepted_client_protocol.cpp`
were written with read-only reference to `client.c` and `file.c` at the same
tmux 3.4 commit. No upstream C file or object enters the production build.

The limited control attachment, pane-output, and session-notification behavior
was checked against `control.c`, `control-notify.c`, `cmd-new-session.c`,
`cmd-rename-session.c`, and `session.c` at the recorded tmux 3.7 commit. The C++
server uses independent bounded pane retention and a committed-event journal;
no upstream source or object enters the production build.

Window membership behavior was checked against `server_link_window`,
`server_unlink_window`, and `session_has` in the surrounding read-only
`server-fn.c` and `session.c` at the recorded parent revision. The C++
entity graph uses independent value types and ownership; those C files
are not production inputs.

Named paste-buffer storage and default paste delivery were checked against the
surrounding read-only `paste.c`, `cmd-set-buffer.c`, `cmd-delete-buffer.c`, and
`cmd-paste-buffer.c` at the recorded parent revision. The C++ implementation is
independent and owns named and automatic buffers with documented paste
fidelity limits. Automatic storage and default paste also follow the pinned
tmux 3.4 and 3.7 sources. No upstream C file or object enters the production
build.

Window `mode-keys` ownership and inheritance were checked against
`options-table.c`, `window.c`, and `cmd-set-option.c` at tmux 3.7's recorded
revision. `src/window/window_options.cpp` translates the editor-derived
startup choice from `tmux.c` and retains its copyright and permission
notice. Its selection of present `VISUAL` before `EDITOR`, basename
matching, and case-sensitive `vi` substring also match the pinned 3.4
source. Independent C++ option tables retain live global defaults and
shared-window overrides; upstream files remain read-only references.

Pane border movement in `src/window/layout.cpp` follows `layout_resize_pane`,
`layout_resize_pane_grow`, and `layout_resize_pane_shrink` in `layout.c` at the
recorded parent revision. Its closest-ancestor selection, preceding border for
the final child, and ordered donor rules retain tmux behavior. The translated
C++ algorithm preserves upstream's copyright and permission notice in that
file. Owned tmux 3.4 and 3.7 fixtures verify the supported resizing subset;
neither fixture is a production dependency.

Absolute sizing in the same layout file also follows
`layout_resize_pane_to` at tmux 3.7 revision
`81f88f8517c9fc5371b56cf117530c6b477c96ac`. It retains the promoted target
child, final-child sign reversal, width-before-height ordering, and shared
donor rules. The existing Nicholas Marriott (2009) and Stephen Kent (2016)
permission notices remain in that file. The pinned 3.4 nonfloating algorithm
uses the same ancestor and donor rules. Owned references verify both versions.

Named layouts in `src/window/layout_presets.cpp` follow `layout-set.c` at
the recorded parent revision. That file retains its copyright and permission
notice. Even, main, mirrored, and tiled arrangements preserve the source's
border and modern residual-cell allocation rules. Owned tmux 3.4 and 3.7
clients select all seven presets, compared with a 3.7 reference server.
The 3.4 source at `9ae69c3795ab5ef6b4d760f6398cd9281151f632` assigns residual
space to the final child in `layout_spread_cell`; independent reference
tests characterize that older allocation and its missing mirrored names.
The C++ window retains logical pane order independently of its geometry tree.

Window-owned preset selection and cycling in `src/window/operations/`
reference `layout_set_select`, `layout_set_next`, and `layout_set_previous`
in tmux 3.7's `layout-set.c` at the same immutable revision. Their derived
implementation retains that file's copyright and permission notice. Stock
spellings and prefix-Space follow `cmd-select-layout.c` and `key-bindings.c`.
Owned stock clients exercise the modern cycle; a 3.4 reference test verifies
the older five-preset ordering difference.

Window zoom ownership in `src/pane/operations/toggle_pane_zoom.cpp`
references `window_zoom`, `window_unzoom`, `window_push_zoom`, and
`window_pop_zoom` in `window.c` at tmux 3.7 revision
`81f88f8517c9fc5371b56cf117530c6b477c96ac`; its copyright and permission
notice remain in the derived implementation. Stock `-Z` meanings and
prefix-`z` reference `cmd-resize-pane.c`, `cmd-select-pane.c`,
`cmd-split-window.c`, and `key-bindings.c` at that revision and the pinned
3.4 revision. Independent C++ `WindowZoom` retains complete pane membership
and the saved partition; neither source tree enters production builds.

The implementation prepares committed pane geometry rather than reproducing
upstream's temporary unzoom/resize/rezoom terminal transitions. Its named
`zoom_resize_commits_final_geometry` adaptation therefore limits terminal
reflow, history, copy-selection, and SIGWINCH equivalence. The separate
`layout_requests_validate_before_effects` adaptation validates unsupported
or invalid requests before changing zoom. See [pane zoom](../README.md#pane-zoom)
for the exposed API and stock subset.

`terminal/` adapts the external C99 [libvterm 0.3.3 library](https://www.leonerd.org.uk/code/libvterm/). Its canonical source archive has SHA-256 `09156f43dd2128bd347cbeebe50d9a571d32c64e0cf18d211197946aff7226e0`. The archive is retained under `third_party/libvterm/`; CMake verifies its digest, extracts it into the selected build tree, and compiles its named C sources with that build's compiler and sanitizer configuration. The C++ terminal component owns parser lifetimes, callback failure containment, retained history, and copied values. Installed native products include libvterm's original MIT license. libvterm does not introduce a dependency on upstream tmux.

The build backports [Vim's UTF-8 continuation correction](https://github.com/vim/vim/commit/b24a1d9291b2d7fe202237a5d531076a095887d6) into a generated `state.c`. One decoder owns UTF-8 continuation, then designated GL character sets map decoded ASCII. This project extension prevents callback batching around malformed UTF-8 from changing character-set selection. The build also adapts [Neovim's right-edge combining predicate](https://github.com/neovim/neovim/commit/814f2629cbcf02b18ff08d394d15835419e563e4) to libvterm's combining loop: a combining mark updates the previous glyph without consuming pending wrap. [Vim's control-width correction](https://github.com/vim/vim/commit/54ffef7eb83f2592833f422b89bf5f30de6b4bb0) prevents encoded C1 controls from moving the cursor before the screen. [Vim's REP correction](https://github.com/vim/vim/commit/785bb3e9b271eb377dbd4157ce281eac7f16a021) ignores repetition before any graphic character exists. Native regressions and retained fuzz inputs reproduce the original failures.

The generated `parser.c` includes unchanged upstream bounds for [numeric CSI arguments](https://github.com/vim/vim/commit/77e7a40af2cab8c0f89a33553af42428b20af233) and [argument count](https://github.com/vim/vim/commit/fe05143f5d70c89e4a14cbf61fee091dc6ba791c). Numeric arguments saturate below the missing-argument sentinel, and argument storage remains capped at 16 entries. CMake checks original and corrected file hashes recorded in the toolchain lock; the extracted external sources remain unchanged. These corrections retain libvterm's MIT license and do not introduce first-party C engine code.

Untrusted OSC numbers and cursor offsets use C-linkage functions implemented in C++23. OSC commands saturate instead of wrapping into another command; screen coordinates remain representable until libvterm applies its geometry bounds. A shared glyph-extent check prevents REP from emitting a partial wide glyph and rejects out-of-row glyph writes before changing any cell. The generated external C copies contain only their declarations and call sites. REP retains libvterm's current-row bounds and pending-wrap behavior; this safety correction does not establish stock-tmux repetition fidelity.

Copy navigation, character selection, and backing reflow in
`src/pane/copy_mode.cpp` follow `window-copy.c`, `grid.c`, and `grid-reader.c` at the recorded
tmux 3.7 revision, with their copyright and permission notices retained in the
derived implementation. The 3.4 source characterizes the older vi cursor and
escape-time differences. Default copy key tables reference `key-bindings.c`
at those pinned revisions; typed adapters invoke the shared pane operations.
These are read-only source references, without upstream build inputs.

Stock read scopes, default row templates, and format semantics reference
`cmd-list-sessions.c`, `cmd-list-windows.c`, `cmd-list-panes.c`,
`cmd-display-message.c`, and `format.c` at the pinned tmux 3.7 revision
`81f88f8517c9fc5371b56cf117530c6b477c96ac` and tmux 3.4 revision
`9ae69c3795ab5ef6b4d760f6398cd9281151f632`. The C++ format tree, typed field
catalogs, and command adapters are independently implemented. Exact default
row templates reproduce public command output. Layout serialization in
`src/window/layout.cpp` follows `layout-custom.c` at the 3.7 revision and
retains the existing copyright and permission notice. Session previous
membership semantics reference `session.c`; history metric differences
reference `grid.c` and are declared adaptations. Native storage accounting
uses libvterm's public `VTermBuilder` allocator interface; it does not patch
or depend on private library layouts. Upstream sources remain read-only
references and never enter production targets.

Command-group preparation, execution ordering, and signal/lock transitions
reference `cmd-parse.y`, `cmd-queue.c`, and `cmd-wait-for.c` at the pinned
tmux 3.4 and 3.7 revisions above. `src/wait_channel/wait_channel_store.cpp`
retains the source copyright and permission notice. The C++ command queue
owns prepared typed requests and move-only continuations independently of
upstream implementation files. Ordinary stdout/stderr use the standard
stream identities from `file.c` at those revisions. Neither baseline sends
a file-drain acknowledgement, so groups mixing ordinary printing and
attachment reject before effects; socket-frame ordering alone cannot order
client-buffered output against server terminal rendering.

Stock `detach-client` independently follows `cmd-detach-client.c`,
`server_client_detach` in `server-client.c`, and command-loop ordering in
`server.c` at the same tmux 3.4 and 3.7 revisions. Both queues treat
`CMD_RETURN_STOP` as successful continuation, without pruning the group.
The C++ `RequestClientDetach` action retains the original session name and
logical attachment until ready commands finish; the existing native detach
operation owns terminal restoration and attachment removal. Unlike upstream's
uninterrupted command passes, C++ passes retain their readiness budgets and
poll between turns. Continuing command traffic can postpone departure; this
scheduling limit is documented rather than presented as full parity.

Command default relationships and selection transitions reference `cmd-find.c`,
`cmd-select-pane.c`, `cmd-select-window.c`, `cmd-split-window.c`,
`cmd-resize-pane.c`, `cmd-select-layout.c`, `cmd-new-window.c`,
`cmd-new-session.c`, `cmd-attach-session.c`, `cmd-copy-mode.c`,
`cmd-send-keys.c`, and `session.c` at those pinned revisions. The C++ context
retains copied identities and checks live membership. It preserves selection
no-ops and detached creation, and rejects stock next/previous navigation of a
sole membership. Exact `select-pane` and `split-window` targets follow
`cmd-find.c`'s activity ordering and current-or-first window membership.
Changed pane selection and splitting retain that membership for subsequent commands; neither queue defaults
nor mutation revisions substitute for activity.
Omitted format, split, pane-selection, resize, layout,
and copy-command targets use `cmd-find.c`'s most-recent-session fallback
through the existing session activity model when
no live current target or attachment applies. Owned tmux 3.4 and 3.7 comparisons
verify that omitted pane targets retain the queued membership and pane across
waits and another client's selection changes.

`send-prefix` independently follows `cmd-send-keys.c` at those same revisions:
the target session supplies `prefix` or `prefix2`, and active modes use their
registered key table before program input. The C++ adapter uses copied
identities and an owned one-byte continuation for bounded input pressure.
Owned reference comparisons cover mode routing, shared-session selection,
and primary/secondary bytes delivered through real PTYs.

`after-copy-mode` and `after-send-keys` follow `cmd-queue.c` and the declared
hook names in `options-table.c` at both pinned releases. The C++ commands
retain parsed flags and the resolved membership through the existing hook
queue. Real references verify repeated-flag formatting, nested suppression,
and failure ordering. Neither baseline declares `after-send-prefix`, despite
the command's general after-hook flag.

`after-paste-buffer` follows `cmd-paste-buffer.c`, `cmd-queue.c`, and
`options-table.c` at the same pinned releases. Owned reference comparisons cover
empty automatic buffers, repeated buffer flags, linked-pane ownership, initial
errors, and nested suppression. Stock writes to its event buffer directly; the
C++ bounded-input adaptation retains bytes and selected hook work across
backpressure. Native tests cover replacement, cancellation, removed or closed
panes, and a nested paste that also waits.

`after-resize-pane` and `after-select-layout` follow `cmd-resize-pane.c`,
`cmd-select-layout.c`, `cmd-queue.c`, and `options-table.c` at both pinned
releases. Real references verify linked targets, repeated flags, successful
no-ops, initial failures, and nested suppression. Layout hooks retain the
resolved pane before execution. Neither release declares `after-next-layout`
or `after-previous-layout`; those commands do not share `after-select-layout`.
Mixed resize forms and unsupported layout syntax retain their documented
rejection before effects.

`after-select-pane` and `after-split-window` follow the explicit hook insertion
in `cmd-select-pane.c` and `cmd-split-window.c` at both pinned releases.
Selection inserts its hook only when the active pane changes. Splitting captures
the created pane. Native tests and real references cover linked ownership,
caller defaults, repeated flags, failures, and nested suppression. Detached
splitting and the remaining pane-selection flags retain their unsupported status.

`after-new-session` and `after-new-window` follow the explicit insertion in
`cmd-new-session.c` and `cmd-new-window.c` at both pinned releases. Hook lookup
and execution use the created target, while detached creation preserves caller
defaults. Native tests and real references cover detached and attached creation,
window selection, repeated flags, initial failures, and nested suppression.
Native tests also preserve the created target through later selection changes.
Local CLI argument preservation references `client.c` command packing and
`cmd-queue.c` hook formats at those revisions. Real C++ and stock servers verify
repeated flags and omitted commands; PTY tests cover attached and bare creation.

Relative pane offsets reference `cmd_find_get_pane_with_window` in `cmd-find.c`
and `window_pane_next_by_number`/`window_pane_previous_by_number` in `window.c`
at both pinned releases. C++ uses the resolved window's live active pane and
logical order, reducing the offset before lookup. Owned comparisons verify
wrapping, no-op context preservation, and linked membership across waits.
Malformed, zero, and oversized counts are rejected; the pinned releases can
silently retain their active pane for these inputs.

Stable command-item insertion and stored failure-group removal follow
`cmdq_insert_after`, `cmdq_get_command`, `cmdq_remove_group`, and `cmdq_next`
in `cmd-queue.c` at the same pinned revisions. The C++ queue uses owned lists,
atomic child preparation, and separate admission contexts. Completion ownership
extends startup retirement across inserted child lists and deferred diagnostics.

Startup's clientless server queue, initial-client barrier, retained causes, and
control error delivery reference `cfg.c`, `cmd-queue.c`, and `server-client.c`
at the pinned tmux 3.4 and 3.7 revisions above. C++ startup owns one explicit
file selection and bounded diagnostic state. Native-first admission and the
`first_identified_client_starts_configuration` quirk are declared adaptations;
default discovery and ordinary pane error presentation remain unimplemented.
Upstream sources remain read-only references and never enter production targets.

Default session naming and attachment preference reference `session.c`,
`cmd-find.c`, `cmd-new-session.c`, and `cmd-attach-session.c` at the pinned
tmux 3.4 and 3.7 revisions above. The C++ implementation separates numeric
name allocation from stable entity identity and records activity independently
of mutation revision. Its bounded supported option parser is independent.
Endpoint startup references `client.c`, `server.c`, and `proc.c` at those
revisions. The C++ launcher uses an independent private socket namespace,
typed absence outcomes, filesystem readiness for startup locking, and a
first-client connection before listener readiness. Upstream files remain
read-only evidence and do not participate in the C++ build.


Initial window naming translates the single-argument display pipeline from
`arguments.c`, `cmd.c`, `utf8.c`, `names.c`, `tmux.c`, and `compat/vis.c` at tmux
3.7 `81f88f8517c9fc5371b56cf117530c6b477c96ac`. Derived C++ retains the donor ISC
and BSD notices. Native installs and Python wheels include the
[donor notices](../third_party/licenses/tmux_window_name.txt). It preserves this
application's bounded valid-name rules.
Window defaults, current-target precedence, initial sizing, and prefix-c reference
`cmd-new-window.c`, `cmd-find.c`, `spawn.c`, `resize.c`, and `key-bindings.c` at
the pinned 3.4/3.7 revisions. The C++ operations retain membership-owned selection
and capture a size value before process creation; upstream remains read-only.

Natural pane exit references `server.c`, `window.c`, `server-fn.c`, `layout.c`,
and `server-client.c` at the pinned tmux 3.4/3.7 revisions above (ISC licensed).
The independent C++ implementation separates child collection, bounded PTY
draining, final-byte publication, partition removal, and client departure.
The 3.7 pending-byte check informs this implementation's empty-read boundary;
descendants holding the slave cannot retain a completed direct child's pane.
Earlier-version drain differences,
remain-on-exit variants, respawning, and exit hooks remain outside this subset.

Client prompt editing and shared recall follow `status_prompt_key`,
`status_prompt_up_history`, `status_prompt_down_history`, and
`status_prompt_add_history` in tmux 3.7's `status.c` at
`81f88f8517c9fc5371b56cf117530c6b477c96ac`. The C++ editor and history sources
retain that file's copyright and permission notice for adapted portions. Those
notices identify upstream provenance, not authorship of the complete C++ files.
The C++ files carry no OpenBSD source-control markers.
UTF-8 byte ownership, byte/count bounds, and safe recall after shared eviction
are explicit C++ contracts. Literal status rendering is independent; its width
adapter calls the pinned libvterm static archive's `vterm_unicode_width` without
copying a Unicode table or importing upstream tmux implementation files.

Attached command-client selection follows `cmd_find_current_client`,
`cmd_find_best_client`, and `cmd_find_client_better` in the same revision's
`cmd-find.c`. `attached_client_selection.cpp` retains its 2015 copyright and
permission notice. Prompts additionally require an active ordinary terminal;
hook-name expansion also accepts attached control clients. The C++ subset
omits upstream environment/TTY inference; client activity uses a server-owned
sequence independent of entity revisions.

Preserving an already active editor follows `cmd_command_prompt_exec` in the
same revision's `cmd-command-prompt.c`. `open_client_prompt.cpp` and
`command_prompt_command.cpp` retain its 2008 copyright and permission notice.
The default prefix-colon binding follows `key-bindings.c` at that revision;
`command_prompt_key_binding.hpp` retains its 2007 notice. The callback's parse
error recipient and normal caller continuation are preserved; C++ displays that
feedback at continuation resumption without allocating another queue item. Exact command-root observation, typed
client-action descriptions, and move-owned edit leases are C++ ownership
contracts used by the independent implementation.

Window navigation's default command arguments and queue admission follow
`key-bindings.c` at the same tmux 3.4/3.7 revisions. The shared
`client_command_queue.cpp` retains the 2007 notice alongside the prompt adapter.
`server-client.c` supplies the input-ordering reference: queued keys follow
commands admitted by preceding keys, with prompt editing handled separately.
Owned reference probes disable `assume-paste-time` to test key ordering without
stock rapid-paste classification. C++ retains suffix bytes through an observed
command root; repeat behavior, mouse keys, and paste heuristics remain outside this subset.

Hook-array storage references `options.c` and `cmd-set-option.c` at the pinned
tmux 3.4 and 3.7 revisions above. Numeric iteration, first-free append,
whole-array shadowing, and indexed empty members were measured on both real
binaries. `hook_table.cpp` retains the donor's 2008 ISC notice. The C++ storage
uses reusable command definitions, bounded owner-local maps, and prepared
replacement before publication. Stock adapters declare atomic failed updates;
waiting bodies use the shared command queue; broader command after-hooks and
public diagnostics remain unfinished.

Built-in hook scopes follow `options-table.c` at the same two revisions.
`HookCatalog` composes entity and command declarations; `ServerHookTables` resolves the
session, window, and pane inheritance chains through current C++ identities.
Real-binary scope probes verify conflicting flags and linked memberships.

Session hook events follow `notify.c` at tmux 3.7 revision
`81f88f8517c9fc5371b56cf117530c6b477c96ac`, checked against tmux 3.4
`9ae69c3795ab5ef6b4d760f6398cd9281151f632`. `hook_event.cpp` and
`server_hook_events.cpp` retain its 2012 ISC notice. Candidate selection follows
`cmd-find.c` at the same revisions: keep a live captured target, otherwise use
the most recently active session. Captured subject names remain independent of
that target. The C++ queue uses typed event items and copied identities, with
bounded post-mutation diagnostics and separate startup completion. Runtime
coverage includes session lifecycle and selection, window rename/layout/size/
pane selection, and pane mode changes. Native operations and stock assignments
reach those shared event producers.

Stock hook adapters reference `options_scope_from_name`, `cmd-set-option.c`,
and `cmd-show-options.c` at those pinned releases. Their scope and array
implementations retain the donor's 2007/2008 ISC notices. Real comparisons
cover empty states, sparse indices, linked owners, and failed-update effects.

`commands/command_display.cpp` shares the existing window-name argument
escaping with hook inspection. It retains the ISC and BSD notices for
`arguments.c`, `utf8.c`, and `compat/vis.c`; the existing installed
`tmux_window_name.txt` notice covers these same donors. The tmux 3.4 extra
backslash before variable prefixes is a declared display difference; tests
also observe the unchanged literal value after hook execution.

Command after-hook selection follows `cmd-queue.c` at the same pinned tmux 3.4
and 3.7 revisions. `commands/command_queue.cpp` retains its 2013 ISC notice.
`hook/hook_invocation.cpp` retains the 2012 event-delivery and 2013 command-queue
notices for shared member selection and independent hook contexts. Initial
invocation selects retained definitions; resumption does not reselect them.
The untargeted `bind-key`, `list-keys`, `unbind-key`, `set-buffer`, and
`list-sessions` hooks also follow `cmdq_find_flag`, `cmdq_fire_command`, and
`cmd-find.c` at those revisions. An absent target flag derives the hook's
initial target from client selection before considering queued defaults.
The independent C++ adapter reuses `AttachedClientSelection`; owned 3.4/3.7
references distinguish recent-session, attached-client, and queued targets.
Read hooks also follow the target declarations in `cmd-display-message.c`,
`cmd-list-panes.c`, and `cmd-list-windows.c` at those revisions. Enumeration
scope does not bypass target resolution. Display's missing session target
falls back to the queue/client context for its hook while its printed entity
context stays empty. Owned references verify both distinctions and repeated flags.
Assignment hooks follow `cmd-set-option.c`, `cmdq_fire_command`, and
`notify_hook` at the same revisions. Global storage does not discard the
command target. After-hook lookup follows the assignment, and automatic
insertion precedes the bodies captured by explicit firing. The C++ queue
orders its already-bounded staged items without adding command-specific
dispatch branches. Owned 3.4/3.7 references cover targets, repeated flags,
self-replacement, removal, errors, nested suppression, and explicit firing order.
Window-selection hooks additionally follow `cmd-select-window.c` at those
revisions: assignment lookup uses the target session, while a direct selection
no-op preserves the caller's context. Real-binary comparisons cover rename,
unchanged/changed/next/previous selection, linked memberships, recursive
suppression, member failures, and continued caller commands on both releases.

Hook fields follow the command-state and notification captures at those same
revisions. `hook/format_fields.cpp` retains their 2012/2013 ISC notices.
`commands/command_arguments.cpp` follows `arguments.c` parsing and display
ordering, retaining its 2010 ISC notice. It uses C++ owned values and validated
command-local declarations. Argument escaping reuses `command_display.cpp`.
Real reference probes cover repeated flag values, grouped presence flags,
positionals, suspension, and pane-mode fields on both releases. The server
explicitly exposes the modern pane-window fields to all callers.

Explicit firing follows `notify_hook` in `notify.c` and the early firing branch
in `cmd-set-option.c` at those revisions. `hook/operations/fire_hook.cpp`
retains their 2012 and 2007 ISC notices. Real-binary comparisons cover literal
and expanded names, ignored assignment flags, missing-target expansion,
fallback lookup, linked targets, nested firing, and retained sparse members
across suspension and replacement.

Stock rename expansion follows `cmd-rename-session.c` and `cmd-rename-window.c`
at the pinned revisions. `session/operations/rename_session_command.cpp` and
`window/operations/rename_window_command.cpp` retain their 2007 ISC notices.
Both C++ adapters use the existing captured target and format catalogs before
calling the literal native rename operations. Real tmux 3.4/3.7 comparisons
cover a noncurrent shared window, its targeted hook owner, original replacement
arguments, and the caller's unchanged command context.

Runtime key tables reference `key-bindings.c`, `server-client.c`, `cmd-send-keys.c`,
`cmd-queue.c`, and `cmd-attach-session.c` at the tmux 3.4/3.7 revisions above.
The C++ implementation retains named table objects separately from client
selections and shares immutable admitted bodies. Initial root preserves the
table-lifetime consequence of unsupported mouse defaults without installing
those bindings. Mode injection captures the effective client separately from
queue ownership, input ownership, and resolved pane membership. Source-file
depth remains a C++ resource constraint across inserted binding bodies.

Stock key adapters reference `cmd-bind-key.c`, `cmd-unbind-key.c`,
`cmd-list-keys.c`, and `cmd-switch-client.c` at those revisions and retain the
applicable permission notices. The shared key-name parser references
`key-string.c`, restricted to identities produced by the current C++ decoder.
Whole/table inspection uses a declared stdout and ordering adaptation; repeat,
mouse, note-only, quiet-unbind, and singleton-selector semantics are excluded.
