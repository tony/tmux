import {
  ServerConnection,
  type ConnectionOptions,
  type HookOwner,
  type HookTableSnapshot,
  type HookDiagnosticsSnapshot,
  type HookSubjectSnapshot,
  type KeyBindingSnapshot,
  type KeyTableSnapshot,
  type KeyTablesSnapshot,
  type CopyModeSnapshot,
  type CopyModeSource,
  type ProgramHistorySource,
  type CommandOutputSource,
  type CopyModeStateSnapshot,
  type CopyPosition,
  type CopySelectionSnapshot,
  type PaneSnapshot,
  type PaneStatusSnapshot,
  type PaneTextSnapshot,
  type PasteBufferSnapshot,
  type RequestOptions,
  type SessionEventStream,
  type SessionEventStreamItem,
  type SessionSnapshot,
  type SessionWindowSelectionSnapshot,
  type StockConnectionCompatibility,
  type StartupConfigurationSnapshot,
  type TmuxError,
  type WindowSnapshot,
  type WindowLayoutSnapshot,
  type WindowOptionsSnapshot,
  type WindowZoomSnapshot,
} from "tmux-cxx";

/** Exercise promise results, byte arrays, bigint identities, and session values. */
async function consumer(client: ServerConnection): Promise<SessionSnapshot> {
  await client.bindKey("typed", "a", "set-buffer typed");
  await client.bindKey("typed", "b", "set-buffer typed", null);
  await client.bindKey("typed", "c", "set-buffer typed", "description", { timeoutMs: 500 });
  const keyTables: KeyTablesSnapshot = await client.keyTables();
  const keyTable: KeyTableSnapshot = keyTables.tables[0];
  const keyBinding: KeyBindingSnapshot = keyTable.bindings[0];
  const keyNote: string | null = keyBinding.note;
  const keyArguments: Buffer[] = keyBinding.commands[0].arguments;
  const keyRemoved: boolean = await client.unbindKey("typed", "a");
  const keyTableRemoved: boolean = await client.removeKeyTable("typed");
  await client.selectClientKeyTable(1n, "root");
  void [keyNote, keyArguments, keyRemoved, keyTableRemoved];
  const owner: HookOwner = { kind: "session", session: 1n };
  await client.setHook(owner, "session-renamed", null);
  const hookIndex: number = await client.appendHook(owner, "session-renamed", "");
  await client.setHookMember(owner, "session-renamed", hookIndex, "");
  const removedHook: boolean = await client.removeHookMember(owner, "session-renamed", hookIndex);
  const unsetHook: boolean = await client.unsetHook(owner, "session-renamed");
  const hooks: HookTableSnapshot = await client.hooks(owner, {
    signal: new AbortController().signal,
  });
  if (hooks.owner.kind === "session") {
    const session: bigint = hooks.owner.session;
    void session;
  }
  const hookArguments: Buffer[] = hooks.hooks[0].members?.[0]?.commands[0]?.arguments ?? [];
  void [removedHook, unsetHook, hookArguments];
  const diagnostics: HookDiagnosticsSnapshot = await client.hookDiagnostics();
  const subject: HookSubjectSnapshot = diagnostics.records[0].subject;
  const failure: TmuxError = diagnostics.records[0].error;
  const discardedHookFailures: bigint = diagnostics.discarded;
  if (subject.kind === "command") {
    const flagValues: Buffer[] = subject.flags[0].values;
    const flagCount: number = subject.flags[0].count;
    const positional: Buffer[] = subject.arguments;
    void [flagValues, flagCount, positional];
  }
  void [failure, discardedHookFailures];
  const startup: StartupConfigurationSnapshot = await client.startupConfiguration();
  const startupPhase: "disabled" | "configured" | "running" | "complete" = startup.phase;
  const startupCauses: string[] = startup.causes;
  const startupTruncated: boolean = startup.causesTruncated;
  void [startupPhase, startupCauses, startupTruncated];
  const request: RequestOptions = { signal: new AbortController().signal, timeoutMs: 150 };
  const settings: ConnectionOptions = {
    timeoutMs: 900,
    maxPending: 16,
    requestWorkers: 2,
    waitWorkers: 2,
  };
  const controlled = new ServerConnection("socket", settings);
  await controlled.signalWaitChannel("typed-signal", request);
  await controlled.waitForSignal("typed-signal", undefined, request);
  await controlled.lockWaitChannel("typed-lock", undefined, request);
  await controlled.unlockWaitChannel("typed-lock", request);
  await controlled.sessions(request);
  await controlled.createSession("controlled", undefined, request);
  await controlled.splitPane(1n, "left_right", undefined, undefined, request);
  await controlled.resizePaneTo(1n, undefined, undefined, request);
  await controlled.waitPaneOutput(1n, Buffer.from("ready"), undefined, request);
  await controlled.subscribeSessions(request);
  await controlled.closeAsync();
  await controlled[Symbol.asyncDispose]();
  const session: SessionSnapshot = await client.createSession("typed", "/bin/sh");
  const pane: bigint = session.pane;
  await client.sendPaneInput(pane, Buffer.from("printf ok\\n\n"));
  const output: Buffer = await client.readPaneOutput(pane);
  const text: PaneTextSnapshot = await client.readPaneText(pane);
  const row: string = text.lines[0];
  const sessions: SessionSnapshot[] = await client.sessions();
  const windowSelection: SessionWindowSelectionSnapshot = await client.sessionWindowSelection(
    session.id,
    request,
  );
  const selectedOwner: string = windowSelection.serverInstance;
  const selectedSession: bigint = windowSelection.session;
  const currentLink: bigint = windowSelection.currentLink;
  const previousLink: bigint | null = windowSelection.previousLink;
  const selectionRevision: bigint = windowSelection.revision;
  void [selectedOwner, selectedSession, currentLink, previousLink, selectionRevision];
  const stream: SessionEventStream = await client.subscribeSessions();
  const event: SessionEventStreamItem | null = await stream.next({ timeoutMs: 500 });
  for await (const observed of stream.events()) {
    const item: SessionEventStreamItem = observed;
    void item;
    break;
  }
  stream.close();
  const compatibility: Promise<StockConnectionCompatibility> = client.stockClientCompatibility(1n);
  await client.renameSession(session.id, row + output.toString("utf8"));
  const renamedWindow: WindowSnapshot = await client.renameWindow(session.window, "typed-window");
  void renamedWindow;
  const arranged: WindowSnapshot = await client.selectLayout(
    session.window,
    "main-horizontal-mirrored",
  );
  void arranged;
  const zoom: WindowZoomSnapshot = await client.togglePaneZoom(pane);
  const observedZoom: WindowZoomSnapshot = await client.windowZoom(session.window);
  const layout: WindowLayoutSnapshot = await client.windowLayout(session.window, request);
  const layoutOwner: string = layout.serverInstance;
  const layoutWindow: bigint = layout.window;
  const savedLayout: string = layout.layout;
  const visibleLayout: string = layout.visibleLayout;
  const layoutRevision: bigint = layout.revision;
  const status: PaneStatusSnapshot = await client.paneStatus(pane, request);
  const statusOwner: string = status.serverInstance;
  const statusPane: bigint = status.pane;
  const historySize: number = status.historySize;
  const historyLimit: number = status.historyLimit;
  const historyBytes: bigint = status.historyBytes;
  const dead: boolean = status.dead;
  const statusRevision: bigint = status.revision;
  void [layoutOwner, layoutWindow, savedLayout, visibleLayout, layoutRevision];
  void [statusOwner, statusPane, historySize, historyLimit, historyBytes, dead, statusRevision];
  const zoomOwner: string = observedZoom.serverInstance;
  const zoomWindow: bigint = observedZoom.window;
  const zoomPane: bigint | null = observedZoom.pane;
  const zoomRevision: bigint = observedZoom.revision;
  await client.selectPane(pane, true);
  await client.selectPane(pane, false);
  await client.selectPane(pane, undefined);
  await client.splitPane(pane, "left_right", undefined, true);
  await client.splitPane(pane, "top_bottom", "/bin/sh", undefined);
  void zoom;
  void zoomOwner;
  void zoomWindow;
  void zoomPane;
  void zoomRevision;
  const nextLayout: WindowSnapshot = await client.nextLayout(session.window);
  const previousLayout: WindowSnapshot = await client.previousLayout(session.window);
  void nextLayout;
  void previousLayout;
  await client.setWindowOption(null, "mode-keys", "vi");
  await client.setWindowOption(session.window, "mode-keys", "emacs");
  const windowOptions: WindowOptionsSnapshot = await client.windowOptions(session.window);
  const modeKeys: "emacs" | "vi" = windowOptions.modeKeys;
  const optionWindow: bigint | null = windowOptions.window;
  const optionRevision: bigint = windowOptions.revision;
  void modeKeys;
  void optionWindow;
  void optionRevision;
  await client.windowOptions(null);
  await client.enterCopyMode(pane);
  await client.moveCopyCursor(pane, "right", 2);
  await client.moveCopyCursorTo(pane, "line_start");
  await client.scrollCopyMode(pane, "page_up");
  await client.beginCopySelection(pane);
  const copySnapshot: CopyModeSnapshot = await client.copyMode(pane);
  const copyMode: CopyModeStateSnapshot | null = copySnapshot.mode;
  if (copyMode !== null) {
    const cursor: CopyPosition = copyMode.cursor;
    const selection: CopySelectionSnapshot | null = copyMode.selection;
    const displayRevision: bigint = copySnapshot.displayRevision;
    const source: CopyModeSource = copyMode.source;
    const sourceRevision: bigint = source.revision;
    const sourceComplete: boolean = source.complete;
    if (source.kind === "program_history") {
      const program: ProgramHistorySource = source;
      const historyLines: number = program.historyLines;
      const alternate: boolean = program.alternateScreen;
      const historyGap: boolean = program.historyGap;
      void [historyLines, alternate, historyGap];
    } else {
      const command: CommandOutputSource = source;
      const discarded: boolean = command.prefixDiscarded;
      void discarded;
    }
    void [sourceRevision, sourceComplete];
    void cursor;
    void selection;
    void displayRevision;
  }
  const copied: PasteBufferSnapshot | null = await client.copySelection(pane, "keep_selection");
  await client.clearCopySelection(pane);
  await client.copySelection(pane);
  await client.cancelCopyMode(pane);
  void copied;
  const nextWindow: SessionSnapshot = await client.nextWindow(session.id);
  const previousWindow: SessionSnapshot = await client.previousWindow(session.id);
  const resized: PaneSnapshot = await client.resizePane(pane, "right");
  const absolute: PaneSnapshot = await client.resizePaneTo(pane, 30, 8);
  await client.resizePaneTo(pane, null, 8);
  await client.resizePaneTo(pane, undefined, 8);
  await client.resizePaneTo(pane, 30, undefined);
  void absolute;
  const automatic: PasteBufferSnapshot | null = await client.addPasteBuffer(Buffer.from("typed"));
  const buffers: PasteBufferSnapshot[] = await client.pasteBuffers();
  await client.pasteTopBuffer(pane);
  if (automatic) {
    const revision: bigint = automatic.revision;
    const byteCount: number = automatic.byteCount;
    const isAutomatic: boolean = automatic.automatic;
    void revision;
    void byteCount;
    void isAutomatic;
  }
  void buffers;
  void resized;
  void nextWindow;
  void previousWindow;
  void event;
  void compatibility;
  return sessions[0];
}
void consumer;

/** Preserve exact effect classifications on native request failures. */
function effects(error: TmuxError): "none" | "possible" | "reported_success" {
  return error.effects;
}
void effects;
