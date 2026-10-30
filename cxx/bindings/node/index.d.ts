// Generated from api/exposure.toml and C++ briefs; do not edit.
import type { Buffer } from "node:buffer";

/** Bound one admitted native request and its caller cancellation. */
export interface RequestOptions {
  /** Limit the whole request to 1 through 900 milliseconds. */
  readonly timeoutMs?: number;
  /** Cancel only this request and await its native retirement. */
  readonly signal?: AbortSignal;
}

/** Bound connection admission and isolate ordinary requests from waits. */
export interface ConnectionOptions {
  /** Default request budget from 1 through 900 milliseconds; defaults to 900. */
  readonly timeoutMs?: number;
  /** Maximum queued, running, and undelivered requests; defaults to 16. */
  readonly maxPending?: number;
  /** Worker count for ordinary requests; defaults to 2. */
  readonly requestWorkers?: number;
  /** Separate worker count for observation waits; defaults to 2. */
  readonly waitWorkers?: number;
}

/** Copy retained failures and cumulative losses without consuming records or awaiting hooks. */
export interface HookDiagnosticsSnapshot {
  /** Server lifetime qualifying every captured identity. */
  readonly serverInstance: string;
  /** Earliest retained failures in observation order. */
  readonly records: HookDiagnostic[];
  /** Omitted failures since startup, saturating at UINT64_MAX. */
  readonly discarded: bigint;
}

/** Copy a hook failure independently of the mutation that triggered it. */
export interface HookDiagnostic {
  /** Supported hook name at invocation. */
  readonly hook: string;
  /** Declared assignment and inheritance scope. */
  readonly scope: "session" | "window" | "pane";
  /** Trigger-time facts, not the failing command's live target. */
  readonly subject: HookSubjectSnapshot;
  /** Candidate target captured before hook delivery. */
  readonly target: HookTargetSnapshot | null;
  /** Hook failure; earlier effects remain committed. */
  readonly error: TmuxError;
}

/** Retain a hook's captured membership without promising those entities still exist. */
export interface HookTargetSnapshot {
  /** Captured session owning the membership. */
  readonly session: bigint;
  /** Session-local membership at capture. */
  readonly windowLink: bigint;
  /** Shared window reached through that membership. */
  readonly window: bigint;
  /** Captured pane, independent of later selection. */
  readonly pane: bigint;
}

/** Preserve session facts independently of its later name or continued existence. */
export interface SessionHookSubject {
  /** Session whose committed change produced the event. */
  readonly id: bigint;
  /** Name captured at that change. */
  readonly name: string;
}

/** Preserve shared-window facts independently of its memberships and later name. */
export interface WindowHookSubject {
  /** Shared window whose state changed. */
  readonly id: bigint;
  /** Window name at the committed change. */
  readonly name: string;
}

/** Preserve a pane identity and its shared window's event-time facts. */
export interface PaneHookSubject {
  /** Pane whose mode changed. */
  readonly id: bigint;
  /** Shared window captured without borrowing its lifetime. */
  readonly window: WindowHookSubject;
}

/** Mark explicit firing, which supplies no entity-event or command-argument facts. */
export interface ExplicitHookSubject {}

/** Copy one parsed command flag without losing repeated occurrences or byte values. */
export interface HookCommandFlag {
  /** Case-sensitive ASCII letter or digit. */
  readonly name: string;
  /** Occurrences, including repeated valueless flags. */
  readonly count: number;
  /** Exact value bytes in input order; empty for presence flags. */
  readonly values: Buffer[];
}

/** Copy the command facts used by hook formats independently of parser storage. */
export interface CommandHookSnapshot {
  /** Canonical command spelling after alias resolution. */
  readonly name: string;
  /** Present flags in ASCII spelling order. */
  readonly flags: HookCommandFlag[];
  /** Exact positional argument bytes after flag parsing. */
  readonly arguments: Buffer[];
}

/** Copy one normalized key and its complete retained command body. */
export interface KeyBindingSnapshot {
  /** Canonical spelling accepted by bind_key. */
  readonly key: string;
  /** Optional user-supplied description. */
  readonly note: string | null;
  /** Commands in execution order, without live targets. */
  readonly commands: CommandSnapshot[];
}

/** Copy one currently named table without retaining its mutable identity. */
export interface KeyTableSnapshot {
  /** Server-local table name. */
  readonly name: string;
  /** Bindings ordered by normalized key identity. */
  readonly bindings: KeyBindingSnapshot[];
}

/** Copy the server's named tables; detached client-retained tables remain private. */
export interface KeyTablesSnapshot {
  /** Owning server's lifetime identity. */
  readonly serverInstance: string;
  /** Tables ordered by name. */
  readonly tables: KeyTableSnapshot[];
}

/** Select the server's global session-hook assignments. */
export interface GlobalSessionHooks {}

/** Select global window-hook assignments, also inherited by panes. */
export interface GlobalWindowHooks {}

/** Select local assignments on a live session. */
export interface SessionHooks {
  /** Session resolved when the operation executes. */
  readonly session: bigint;
}

/** Select shared-window assignments, also inherited by its panes. */
export interface WindowHooks {
  /** Shared window independent of its session memberships. */
  readonly window: bigint;
}

/** Select local assignments on a live pane. */
export interface PaneHooks {
  /** Pane resolved when the operation executes. */
  readonly pane: bigint;
}

/** Copy a validated command's canonical name and decoded arguments without executable state. */
export interface CommandSnapshot {
  /** Canonical command name after alias resolution. */
  readonly name: string;
  /** Exact argument bytes, excluding the command name. */
  readonly arguments: Buffer[];
}

/** Copy one occupied array index, including an explicitly empty command body. */
export interface HookMemberSnapshot {
  /** Sparse array index retained independently of vector position. */
  readonly index: number;
  /** Validated commands in execution order. */
  readonly commands: CommandSnapshot[];
}

/** Describe one supported hook and its local override without resolving inheritance. */
export interface HookSnapshot {
  /** Supported canonical hook name. */
  readonly name: string;
  /** Declared inheritance chain, independent of the selected assignment owner. */
  readonly scope: "session" | "window" | "pane";
  /** Absence inherits; an empty vector suppresses inheritance; occupied indices sort numerically. */
  readonly members: HookMemberSnapshot[] | null;
}

/** Copy all supported declarations for one owner together with their local assignments. */
export interface HookTableSnapshot {
  /** Server whose identities qualify this copied value. */
  readonly serverInstance: string;
  /** Global table or entity identity, without extending its lifetime. */
  readonly owner: HookOwner;
  /** Scope-compatible declarations in catalog contribution order. */
  readonly hooks: HookSnapshot[];
}

/** Copy startup progress and retained causes without consuming diagnostic delivery. */
export interface StartupConfigurationSnapshot {
  /** Server lifetime owning this configuration state. */
  readonly serverInstance: string;
  /** Selected startup file's current execution boundary. */
  readonly phase: "disabled" | "configured" | "running" | "complete";
  /** Ordered retained single-line UTF-8 startup errors, independent of query success. */
  readonly causes: string[];
  /** Additional causes exceeded the server's diagnostic retention bound. */
  readonly causesTruncated: boolean;
}

/** A session value that survives deletion and connection disposal. */
export interface SessionSnapshot {
  /** Stable session identity within the observed server instance. */
  readonly id: bigint;
  /** Window selected through this session's current link. */
  readonly window: bigint;
  /** Session membership connecting the selected window to this session. */
  readonly link: bigint;
  /** Selected pane within the linked window. */
  readonly pane: bigint;
  /** Session name at this observation revision. */
  readonly name: string;
  /** Server mutation revision of this session's most recent change. */
  readonly revision: bigint;
}

/** Qualify one next-session-event position by its owning server lifetime. */
export interface SessionEventCursor {
  /** Server lifetime that issued this cursor. */
  readonly serverInstance: string;
  /** Absolute sequence of the next session event to read. */
  readonly nextSequence: bigint;
}

/** Copy session-owned current and previous membership selection without changing shared windows. */
export interface SessionWindowSelectionSnapshot {
  /** Server lifetime owning these memberships. */
  readonly serverInstance: string;
  /** Session whose selection history was observed. */
  readonly session: bigint;
  /** Currently selected membership in this session. */
  readonly currentLink: bigint;
  /** Most recently selected surviving alternative. */
  readonly previousLink: bigint | null;
  /** Session metadata revision observed by this query. */
  readonly revision: bigint;
}

/** Pair materialized sessions with the first committed session event after their snapshot. */
export interface SessionObservation {
  /** Sessions materialized at one server-thread boundary. */
  readonly sessions: SessionSnapshot[];
  /** First event committed after that snapshot boundary. */
  readonly nextEvent: SessionEventCursor;
}

/** Record one fully materialized session creation after its entity graph is consistent. */
export interface SessionCreatedEvent {
  /** Created session value at the committed revision. */
  readonly session: SessionSnapshot;
}

/** Record one committed session-name change. */
export interface SessionRenamedEvent {
  /** Renamed session identity. */
  readonly session: bigint;
  /** Replacement name after validation. */
  readonly name: string;
  /** Server mutation revision that committed the name. */
  readonly revision: bigint;
}

/** Preserve a removed session's final identity and name for later observers. */
export interface SessionClosedEvent {
  /** Removed session identity. */
  readonly session: bigint;
  /** Final session name before removal. */
  readonly name: string;
  /** Server mutation revision that committed removal. */
  readonly revision: bigint;
}

/** Pair one committed session event with its absolute observation sequence. */
export interface SessionEventRecord {
  /** Absolute sequence assigned after the session mutation commits. */
  readonly sequence: bigint;
  /** Copied session fact retained independently of later state. */
  readonly event: SessionEvent;
}

/** Carry copied session-event records and the cursor immediately following them. */
export interface SessionEventBatch {
  /** Ordered session records at or after the cursor. */
  readonly records: SessionEventRecord[];
  /** Cursor following every returned record. */
  readonly nextCursor: SessionEventCursor;
}

/** Report discarded session history together with its replacement atomic observation. */
export interface SessionEventGap {
  /** Cursor whose unread session-event prefix is no longer retained. */
  readonly missedFrom: SessionEventCursor;
  /** Current sessions and the first event following their replacement snapshot. */
  readonly replacement: SessionObservation;
}

/** Copy server-global paste-buffer metadata without retaining its stored bytes. */
export interface PasteBufferSnapshot {
  /** Name resolved against the current server store. */
  readonly name: string;
  /** Stored byte count, bounded to 256 KiB. */
  readonly byteCount: number;
  /** Automatic buffers participate in default paste and eviction. */
  readonly automatic: boolean;
  /** Server mutation revision at the buffer's last replacement. */
  readonly revision: bigint;
}

/** Copy the server-owned zoom target of one shared window. */
export interface WindowZoomSnapshot {
  /** Server lifetime owning this window. */
  readonly serverInstance: string;
  /** Shared window whose visible partition was observed. */
  readonly window: bigint;
  /** Pane filling the visible window, absent when the full partition is visible. */
  readonly pane: bigint | null;
  /** Shared-window metadata revision that produced this zoom state. */
  readonly revision: bigint;
}

/** Copy a shared window's complete and displayed partitions in tmux layout syntax. */
export interface WindowLayoutSnapshot {
  /** Server instance owning this window identity. */
  readonly serverInstance: string;
  /** Shared window whose partitions were copied. */
  readonly window: bigint;
  /** Complete partition, including every pane hidden by zoom. */
  readonly layout: string;
  /** Currently displayed partition, containing only the fullscreen pane during zoom. */
  readonly visibleLayout: string;
  /** Shared window revision establishing these partitions. */
  readonly revision: bigint;
}

/** Copy terminal storage and completed-program facts for one pane. */
export interface PaneStatusSnapshot {
  /** Server instance owning this pane identity. */
  readonly serverInstance: string;
  /** Pane whose retained terminal and completed-program state were observed. */
  readonly pane: bigint;
  /** Retained primary scrollback rows, including while the alternate screen is active. */
  readonly historySize: number;
  /** Maximum retained primary scrollback rows. */
  readonly historyLimit: number;
  /** Bytes requested by live libvterm allocations plus retained C++ history cell capacity. */
  readonly historyBytes: bigint;
  /** Whether the PTY closed and an owned child wait status was collected. */
  readonly dead: boolean;
  /** Terminal revision plus one after completed-program death. */
  readonly revision: bigint;
}

/** Copy effective window options with their server owner and mutation revision. */
export interface WindowOptionsSnapshot {
  /** Server lifetime owning these options. */
  readonly serverInstance: string;
  /** Shared window identity, absent for server-wide window defaults. */
  readonly window: bigint | null;
  /** Effective emacs or vi copy-mode key convention. */
  readonly modeKeys: "emacs" | "vi";
  /** Window metadata revision, or current server metadata revision for global defaults. */
  readonly revision: bigint;
}

/** Own interpreted pane text and freshness independently of raw bytes and client rendering. */
export interface PaneTextSnapshot {
  /** Server instance owning this text observation. */
  readonly serverInstance: string;
  /** Pane identity within the observed server instance. */
  readonly pane: bigint;
  /** Terminal parser/resize sequence, distinct from server metadata revisions. */
  readonly revision: bigint;
  /** Program terminal height in character cells. */
  readonly rows: number;
  /** Program terminal width in character cells. */
  readonly columns: number;
  /** Zero-based cursor row within the active screen. */
  readonly cursorRow: number;
  /** Zero-based cursor column within the active screen. */
  readonly cursorColumn: number;
  /** Requested terminal cursor visibility. */
  readonly cursorVisible: boolean;
  /** The alternate screen is active. */
  readonly alternateScreen: boolean;
  /** Every consumed chunk completed without a contained terminal callback failure. */
  readonly complete: boolean;
  /** Owned UTF-8 rows; wide-cell continuations add no extra text or spaces. */
  readonly lines: string[];
  /** Number of retained primary terminal-history rows. */
  readonly historyLines: number;
  /** An earlier terminal-history prefix was discarded; this cannot recover raw bytes. */
  readonly historyGap: boolean;
  /** The PTY and program-input queue still accept input. */
  readonly inputOpen: boolean;
  /** Accepted input or terminal replies still await PTY delivery. */
  readonly inputPending: boolean;
}

/** Materialize one pane's window ownership, layout geometry, and selection state. */
export interface PaneSnapshot {
  /** Stable pane identity within the observed server. */
  readonly id: bigint;
  /** Shared window that exclusively owns this pane. */
  readonly window: bigint;
  /** Zero-based top row within the shared window. */
  readonly top: number;
  /** Zero-based left column within the shared window. */
  readonly left: number;
  /** Program-terminal height excluding layout borders. */
  readonly rows: number;
  /** Program-terminal width excluding layout borders. */
  readonly columns: number;
  /** Whether the owning window currently selects this pane. */
  readonly active: boolean;
  /** Owning window revision that produced this geometry. */
  readonly revision: bigint;
}

/** Copy one client's attachment and terminal size without exposing live resources. */
export interface ClientSnapshot {
  /** Stable identity for this server-side client lifetime. */
  readonly id: bigint;
  /** Attached retained session, absent while detached. */
  readonly session: bigint | null;
  /** Session name reported by the latest completed detachment. */
  readonly detachedFrom: string;
  /** Stock identification completed for this client. */
  readonly identified: boolean;
  /** An ordinary terminal route is available for attachment. */
  readonly hasTerminal: boolean;
  /** Outer terminal rows, or zero without a usable terminal. */
  readonly rows: number;
  /** Outer terminal columns, or zero without a usable terminal. */
  readonly columns: number;
  /** Most recent client mutation in the server sequence. */
  readonly revision: bigint;
}

/** Report selected framing, unknown release evidence, effective support, and active adaptations. */
export interface StockConnectionCompatibility {
  /** Selected wire layout identity, separate from a tmux release. */
  readonly profile: string;
  /** Remote tmux release from trusted metadata or a verified server response. */
  readonly release: string;
  /** True until the remote tmux endpoint supplies trustworthy release evidence. */
  readonly releaseUncertain: boolean;
  /** Adapter role whose behavior this report assesses. */
  readonly direction: string;
  /** Requested stock connection behavior. */
  readonly mode: string;
  /** Effective release-support tier without implying complete older-version parity. */
  readonly tier: string;
  /** Effective capability fidelity for the requested mode. */
  readonly support: string;
  /** Evidence status; a profile match alone proves no behavioral baseline. */
  readonly verification: string;
  /** Registered command spellings available under this connection policy. */
  readonly commands: string[];
  /** Active named adaptations; an empty list means none. */
  readonly quirks: string[];
  /** Conformance and detection facts supporting this report. */
  readonly evidence: string[];
  /** Observable restrictions and missing release evidence. */
  readonly limitations: string[];
}

/** Materialized window state shared by all sessions linked to that window. */
export interface WindowSnapshot {
  /** Stable window identity within the observed server. */
  readonly id: bigint;
  /** Active pane shared by every link to this window. */
  readonly pane: bigint;
  /** Window name at this revision. */
  readonly name: string;
  /** Shared program-terminal height selected by attached clients. */
  readonly rows: number;
  /** Shared program-terminal width selected by attached clients. */
  readonly columns: number;
  /** Server mutation revision of the window's most recent change. */
  readonly revision: bigint;
}

/** Materialized membership assigning a shared window an index within one session. */
export interface WindowLinkSnapshot {
  /** Stable membership identity within the observed server. */
  readonly id: bigint;
  /** Session owning this membership and its index. */
  readonly session: bigint;
  /** Shared window retained while any membership exists. */
  readonly window: bigint;
  /** Window index within this membership's session. */
  readonly index: number;
  /** Server mutation revision establishing this membership. */
  readonly revision: bigint;
}

/** Locate a cell in chronological frozen copy-mode backing, including retained history. */
export interface CopyPosition {
  /** Absolute zero-based backing row. */
  readonly row: number;
  /** Zero-based cell column, including a permitted end-of-line position. */
  readonly column: number;
}

/** Copy an explicit character selection in frozen backing coordinates. */
export interface CopySelectionSnapshot {
  /** Absolute backing cell where character selection began. */
  readonly anchor: CopyPosition;
  /** Current cursor endpoint; extraction inclusion follows the live window key convention. */
  readonly end: CopyPosition;
}

/** Retain program parser and primary-history evidence captured when copy mode began. */
export interface ProgramHistorySource {
  /** Captured program-parser revision, independent of view changes. */
  readonly revision: bigint;
  /** Captured primary-history rows before copy-owned reflow. */
  readonly historyLines: number;
  /** Alternate capture excludes hidden primary history. */
  readonly alternateScreen: boolean;
  /** Captured program state had no contained parser failure. */
  readonly complete: boolean;
  /** A primary-history prefix was discarded before capture. */
  readonly historyGap: boolean;
}

/** Describe retained printed command backing without claiming program-history evidence. */
export interface CommandOutputSource {
  /** Command backing revision, independent of the pane program parser. */
  readonly revision: bigint;
  /** Command backing had no contained parser failure. */
  readonly complete: boolean;
  /** Earlier command rows were discarded from this bounded backing. */
  readonly prefixDiscarded: boolean;
}

/** Own the copy viewport, selection, and explicit program or command source evidence. */
export interface CopyModeStateSnapshot {
  /** Current copy viewport height in character cells. */
  readonly rows: number;
  /** Current copy viewport width in character cells. */
  readonly columns: number;
  /** Retained backing row count after any copy-owned reflow. */
  readonly backingLines: number;
  /** Absolute backing row displayed at the viewport's top. */
  readonly viewportTop: number;
  /** Absolute frozen-backing cursor, including a permitted end-of-line position. */
  readonly cursor: CopyPosition;
  /** Explicit character selection, absent until selection begins. */
  readonly selection: CopySelectionSnapshot | null;
  /** Retained source evidence, qualified independently of copy navigation and geometry. */
  readonly source: CopyModeSource;
  /** Live inherited window convention for input, movement, and extraction. */
  readonly modeKeys: "emacs" | "vi";
  /** Selection-highlight convention captured when this mode was entered. */
  readonly highlightKeys: "emacs" | "vi";
  /** Owned UTF-8 visible rows; wide-cell continuations add no duplicate text. */
  readonly lines: string[];
}

/** Observe one pane's copy mode without borrowing server or backing storage. */
export interface CopyModeSnapshot {
  /** Server instance owning this pane and copy observation. */
  readonly serverInstance: string;
  /** Pane identity within the observed server instance. */
  readonly pane: bigint;
  /** Freshness of the pane's chosen display, independent of program-parser revisions. */
  readonly displayRevision: bigint;
  /** Copy or command-output mode, absent while the pane displays its program screen. */
  readonly mode: CopyModeStateSnapshot | null;
}

export type HookSubjectSnapshot =
  | (SessionHookSubject & { readonly kind: "session" })
  | (WindowHookSubject & { readonly kind: "window" })
  | (PaneHookSubject & { readonly kind: "pane" })
  | (CommandHookSnapshot & { readonly kind: "command" })
  | (ExplicitHookSubject & { readonly kind: "explicit" });

export type HookOwner =
  | (GlobalSessionHooks & { readonly kind: "global_session" })
  | (GlobalWindowHooks & { readonly kind: "global_window" })
  | (SessionHooks & { readonly kind: "session" })
  | (WindowHooks & { readonly kind: "window" })
  | (PaneHooks & { readonly kind: "pane" });

export type SessionEvent =
  | (SessionCreatedEvent & { readonly kind: "session_created" })
  | (SessionRenamedEvent & { readonly kind: "session_renamed" })
  | (SessionClosedEvent & { readonly kind: "session_closed" });

export type SessionEventStreamItem =
  | (SessionEventRecord & { readonly kind: "event" })
  | (SessionEventGap & { readonly kind: "gap" });

export type CopyModeSource =
  | (ProgramHistorySource & { readonly kind: "program_history" })
  | (CommandOutputSource & { readonly kind: "command_output" });

/** Bound one stream wait and its cancellation to the caller. */
export interface SessionEventStreamOptions {
  /** Wait from 1 through 750 milliseconds before returning null. */
  readonly timeoutMs?: number;
  /** Close this stream when the caller aborts an admitted wait. */
  readonly signal?: AbortSignal;
}

/** Own one session observer's cursor, buffered batch, cancellation, and recovery path. */
export interface SessionEventStream extends AsyncIterable<SessionEventStreamItem> {
  /** Copy the atomic session baseline established when this stream was created. */
  readonly initial: SessionObservation;
  /** Return one event, gap recovery, or no item after a 1..750 millisecond wait. */
  next(options?: SessionEventStreamOptions): Promise<SessionEventStreamItem | null>;
  /** Iterate committed items until closure or cancellation. */
  events(options?: SessionEventStreamOptions): AsyncIterable<SessionEventStreamItem>;
  /** Cancel an admitted wait and reject later reads while preserving server state. */
  close(): void;
  /** Close this stream during asynchronous resource disposal. */
  [Symbol.asyncDispose](): Promise<void>;
}

/** A native failure with its classification and operation context. */
export interface TmuxError extends Error {
  readonly name: "TmuxError";
  readonly code: string;
  readonly operation: string;
  readonly serverInstance: string;
  /** Report native submission effects without promising rollback. */
  readonly effects: "none" | "possible" | "reported_success";
}

/** Control a persistent server without owning its sessions. */
export class ServerConnection {
  /** Bind native requests to the named server endpoint without starting a daemon. */
  constructor(socket: string, options?: ConnectionOptions);
  /** Read retained hook failures and cumulative losses from the connected server. */
  hookDiagnostics(options?: RequestOptions): Promise<HookDiagnosticsSnapshot>;
  /** Replace a key binding on the connected server after complete body validation. */
  bindKey(
    table: string,
    key: string,
    commandText: string,
    note?: string | null,
    options?: RequestOptions,
  ): Promise<void>;
  /** Remove one key on the connected server and report whether it existed. */
  unbindKey(table: string, key: string, options?: RequestOptions): Promise<boolean>;
  /** Remove a named table and reset clients selecting that exact table object. */
  removeKeyTable(table: string, options?: RequestOptions): Promise<boolean>;
  /** Copy the connected server's current named tables and command bodies. */
  keyTables(options?: RequestOptions): Promise<KeyTablesSnapshot>;
  /** Select an existing table for one attached client on the connected server. */
  selectClientKeyTable(client: bigint, table: string, options?: RequestOptions): Promise<void>;
  /** Assign a local hook on the connected server; absent text creates an empty override. */
  setHook(
    owner: HookOwner,
    name: string,
    commandText: string | null,
    options?: RequestOptions,
  ): Promise<void>;
  /** Append a hook body on the connected server and return its first free local index. */
  appendHook(
    owner: HookOwner,
    name: string,
    commandText: string,
    options?: RequestOptions,
  ): Promise<number>;
  /** Replace one hook member on the connected server after complete body validation. */
  setHookMember(
    owner: HookOwner,
    name: string,
    index: number,
    commandText: string,
    options?: RequestOptions,
  ): Promise<void>;
  /** Remove a hook member on the connected server and report whether it existed. */
  removeHookMember(
    owner: HookOwner,
    name: string,
    index: number,
    options?: RequestOptions,
  ): Promise<boolean>;
  /** Restore hook inheritance on the connected server and report whether an override existed. */
  unsetHook(owner: HookOwner, name: string, options?: RequestOptions): Promise<boolean>;
  /** Inspect supported hooks and local overrides on the connected server. */
  hooks(owner: HookOwner, options?: RequestOptions): Promise<HookTableSnapshot>;
  /** Copy startup progress and retained causes without consuming them. */
  startupConfiguration(options?: RequestOptions): Promise<StartupConfigurationSnapshot>;
  /** Create a persistent PTY-backed session with a valid UTF-8 name on the connected server. */
  createSession(name: string, command?: string, options?: RequestOptions): Promise<SessionSnapshot>;
  /** Materialize session values from the connected server. */
  sessions(options?: RequestOptions): Promise<SessionSnapshot[]>;
  /** Copy session-owned current and previous memberships through one scoped native query. */
  sessionWindowSelection(
    session: bigint,
    options?: RequestOptions,
  ): Promise<SessionWindowSelectionSnapshot>;
  /** Materialize sessions and the first committed event after their snapshot boundary. */
  observeSessions(options?: RequestOptions): Promise<SessionObservation>;
  /** Read retained committed events from an owner-qualified cursor. */
  readSessionEvents(
    cursor: SessionEventCursor,
    options?: RequestOptions,
  ): Promise<SessionEventBatch>;
  /** Await retained events for 1..750 milliseconds, returning an empty batch on expiry. */
  waitSessionEvents(
    cursor: SessionEventCursor,
    timeoutMs?: number,
    options?: RequestOptions,
  ): Promise<SessionEventBatch>;
  /** Rename a session resolved against the current server instance. */
  renameSession(session: bigint, name: string, options?: RequestOptions): Promise<void>;
  /** Explicitly remove a session; closing this connection never invokes this operation. */
  killSession(session: bigint, options?: RequestOptions): Promise<void>;
  /** Queue up to 64 KiB of input; accepted bytes may be delivered after completion. */
  sendPaneInput(pane: bigint, bytes: Uint8Array, options?: RequestOptions): Promise<void>;
  /** Read retained raw pane output and report discarded history as a gap. */
  readPaneOutput(pane: bigint, options?: RequestOptions): Promise<Buffer>;
  /** Await a nonempty byte pattern with a deadline of 1..750 milliseconds. */
  waitPaneOutput(
    pane: bigint,
    needle: Uint8Array,
    timeoutMs?: number,
    options?: RequestOptions,
  ): Promise<Buffer>;
  /** Link a shared window at an unused index in the destination session. */
  linkWindow(
    window: bigint,
    session: bigint,
    index: number,
    options?: RequestOptions,
  ): Promise<WindowLinkSnapshot>;
  /** Remove one window membership while preserving windows retained by other memberships. */
  unlinkWindow(windowLink: bigint, options?: RequestOptions): Promise<void>;
  /** Materialize a session's window memberships in index order. */
  windowLinks(session: bigint, options?: RequestOptions): Promise<WindowLinkSnapshot[]>;
  /** Materialize shared window state independently of its session memberships. */
  window(window: bigint, options?: RequestOptions): Promise<WindowSnapshot>;
  /** Create a PTY-backed window at an unused session index without selecting it. */
  createWindow(
    session: bigint,
    index: number,
    name: string,
    command?: string,
    options?: RequestOptions,
  ): Promise<WindowLinkSnapshot>;
  /** Select a window membership and return its owning session. */
  selectWindow(windowLink: bigint, options?: RequestOptions): Promise<SessionSnapshot>;
  /** Rename a shared window while preserving every session membership and selection. */
  renameWindow(window: bigint, name: string, options?: RequestOptions): Promise<WindowSnapshot>;
  /** Select the session's next window index, wrapping after its final membership. */
  nextWindow(session: bigint, options?: RequestOptions): Promise<SessionSnapshot>;
  /** Arrange a shared window using a named tmux preset, preserving pane order and selection. */
  selectLayout(
    window: bigint,
    preset:
      | "even-horizontal"
      | "even-vertical"
      | "main-horizontal"
      | "main-horizontal-mirrored"
      | "main-vertical"
      | "main-vertical-mirrored"
      | "tiled",
    options?: RequestOptions,
  ): Promise<WindowSnapshot>;
  /** Arrange the next named layout, choosing even-horizontal before any preset selection. */
  nextLayout(window: bigint, options?: RequestOptions): Promise<WindowSnapshot>;
  /** Arrange the previous named layout, choosing tiled before any preset selection. */
  previousLayout(window: bigint, options?: RequestOptions): Promise<WindowSnapshot>;
  /** Select the session's previous window index, wrapping before its first membership. */
  previousWindow(session: bigint, options?: RequestOptions): Promise<SessionSnapshot>;
  /** Copy pane text with terminal freshness and program-input state, separately from raw bytes. */
  readPaneText(pane: bigint, options?: RequestOptions): Promise<PaneTextSnapshot>;
  /** Materialize connection-lifetime clients in stable identity order. */
  clients(options?: RequestOptions): Promise<ClientSnapshot[]>;
  /** Attach an identified ordinary client to a retained session. */
  attachClient(client: bigint, session: bigint, options?: RequestOptions): Promise<ClientSnapshot>;
  /** End one client's attachment while retaining both client and session. */
  detachClient(client: bigint, options?: RequestOptions): Promise<ClientSnapshot>;
  /** Remeasure an attached client's retained TTY and resize its selected window. */
  resizeClient(client: bigint, options?: RequestOptions): Promise<ClientSnapshot>;
  /** Copy one stock client's selected wire profile, evidence, support, and limits. */
  stockClientCompatibility(
    client: bigint,
    options?: RequestOptions,
  ): Promise<StockConnectionCompatibility>;
  /** Split one pane, start its command, and optionally zoom the selected new pane. */
  splitPane(
    pane: bigint,
    orientation: "left_right" | "top_bottom",
    command?: string,
    zoomNewPane?: boolean,
    options?: RequestOptions,
  ): Promise<PaneSnapshot>;
  /** Materialize a shared window's panes in logical pane order. */
  panes(window: bigint, options?: RequestOptions): Promise<PaneSnapshot[]>;
  /** Move a pane border by cells, preserving window size and selection. */
  resizePane(
    pane: bigint,
    direction: "left" | "right" | "up" | "down",
    cells?: number,
    options?: RequestOptions,
  ): Promise<PaneSnapshot>;
  /** Request positive absolute columns then rows while preserving window size and selection. */
  resizePaneTo(
    pane: bigint,
    columns?: number | null,
    rows?: number | null,
    options?: RequestOptions,
  ): Promise<PaneSnapshot>;
  /** Select a live pane, optionally transferring existing zoom to a different pane. */
  selectPane(pane: bigint, preserveZoom?: boolean, options?: RequestOptions): Promise<PaneSnapshot>;
  /** Toggle shared-window zoom; singletons stay unzoomed and unzooming retains selection. */
  togglePaneZoom(pane: bigint, options?: RequestOptions): Promise<WindowZoomSnapshot>;
  /** Copy a shared window's owner-qualified zoom target and metadata revision. */
  windowZoom(window: bigint, options?: RequestOptions): Promise<WindowZoomSnapshot>;
  /** Copy complete and visible tmux layout strings without changing shared window geometry. */
  windowLayout(window: bigint, options?: RequestOptions): Promise<WindowLayoutSnapshot>;
  /** Observe primary history storage and completed program exit independently of pane metadata. */
  paneStatus(pane: bigint, options?: RequestOptions): Promise<PaneStatusSnapshot>;
  /** Store up to 256 KiB under an explicit server-global paste-buffer name. */
  setPasteBuffer(name: string, bytes: Uint8Array, options?: RequestOptions): Promise<void>;
  /** Copy arbitrary bytes from one explicitly named server-global paste buffer. */
  readPasteBuffer(name: string, options?: RequestOptions): Promise<Buffer>;
  /** Delete one explicitly named server-global paste buffer. */
  deletePasteBuffer(name: string, options?: RequestOptions): Promise<void>;
  /** Queue one named buffer for a pane using tmux's default line separator. */
  pasteBufferIntoPane(name: string, pane: bigint, options?: RequestOptions): Promise<void>;
  /** Create a nonempty automatic buffer, evicting the oldest automatic entry at capacity. */
  addPasteBuffer(bytes: Uint8Array, options?: RequestOptions): Promise<PasteBufferSnapshot | null>;
  /** Copy named and automatic buffer metadata in newest-first storage order. */
  pasteBuffers(options?: RequestOptions): Promise<PasteBufferSnapshot[]>;
  /** Queue the newest automatic buffer for a live pane; an empty automatic store adds no input. */
  pasteTopBuffer(pane: bigint, options?: RequestOptions): Promise<void>;
  /** Assign a global window default or one shared window's explicit option override. */
  setWindowOption(
    target: bigint | null,
    name: string,
    value: string,
    options?: RequestOptions,
  ): Promise<void>;
  /** Copy owner-qualified effective window options or their global defaults. */
  windowOptions(target: bigint | null, options?: RequestOptions): Promise<WindowOptionsSnapshot>;
  /** Freeze retained pane backing; re-entry preserves the existing mode and selection. */
  enterCopyMode(pane: bigint, options?: RequestOptions): Promise<void>;
  /** Move a frozen cursor by relative cells; zero count preserves mode state. */
  moveCopyCursor(
    pane: bigint,
    direction: "left" | "right" | "up" | "down",
    count?: number,
    options?: RequestOptions,
  ): Promise<void>;
  /** Move a frozen cursor to an uncounted logical-line or history boundary. */
  moveCopyCursorTo(
    pane: bigint,
    destination: "line_start" | "line_end" | "history_start" | "history_end",
    options?: RequestOptions,
  ): Promise<void>;
  /** Scroll frozen backing by line or page steps; zero count preserves mode state. */
  scrollCopyMode(
    pane: bigint,
    motion: "line_up" | "line_down" | "half_page_up" | "half_page_down" | "page_up" | "page_down",
    count?: number,
    options?: RequestOptions,
  ): Promise<void>;
  /** Begin character selection at the current frozen cursor. */
  beginCopySelection(pane: bigint, options?: RequestOptions): Promise<void>;
  /** Clear selection and clip its cursor using current window keys. */
  clearCopySelection(pane: bigint, options?: RequestOptions): Promise<void>;
  /** Store selected cells as an automatic buffer before clearing selection or leaving copy mode. */
  copySelection(
    pane: bigint,
    disposition?: "keep_selection" | "clear_selection" | "cancel_mode",
    options?: RequestOptions,
  ): Promise<PasteBufferSnapshot | null>;
  /** Leave copy mode for the live program display; inactive panes stay unchanged. */
  cancelCopyMode(pane: bigint, options?: RequestOptions): Promise<void>;
  /** Copy owner-qualified mode state and display freshness, including inactive observations. */
  copyMode(pane: bigint, options?: RequestOptions): Promise<CopyModeSnapshot>;
  /** Consume a remembered named signal or await one for 1..750 milliseconds. */
  waitForSignal(channel: string, timeoutMs?: number, options?: RequestOptions): Promise<void>;
  /** Signal a server-global named channel, waking waiters or remembering the transition. */
  signalWaitChannel(channel: string, options?: RequestOptions): Promise<void>;
  /** Acquire a server-global named lock within 1..750 milliseconds; closing does not unlock it. */
  lockWaitChannel(channel: string, timeoutMs?: number, options?: RequestOptions): Promise<void>;
  /** Release a server-global named lock explicitly, transferring it to a queued contender. */
  unlockWaitChannel(channel: string, options?: RequestOptions): Promise<void>;
  /** Establish an atomic session baseline and an independently cancellable event stream. */
  subscribeSessions(options?: RequestOptions): Promise<SessionEventStream>;
  /** Close this facade's request admission while preserving persistent sessions. */
  close(): void;
  /** Close admission and await all owned native requests and deliveries. */
  closeAsync(): Promise<void>;
  /** Drain this connection during asynchronous resource disposal. */
  [Symbol.asyncDispose](): Promise<void>;
}
