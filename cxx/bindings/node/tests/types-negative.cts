import { ServerConnection, type CopyModeSource, type TmuxError } from "tmux-cxx";

/** Require argument, return-assignment, and missing-export diagnostics. */
async function consumer(client: ServerConnection): Promise<void> {
  await client.bindKey("typed", "x", Buffer.from("set-buffer bytes"));
  await client.bindKey("typed", "x", "set-buffer text", 1);
  await client.selectClientKeyTable(1, "root");
  const wrongKeyTable: string = await client.keyTables();
  const keyTables = await client.keyTables();
  const wrongKeyArguments: string[] = keyTables.tables[0].bindings[0].commands[0].arguments;
  keyTables.tables[0].bindings[0].note = "reassigned";
  void [wrongKeyTable, wrongKeyArguments];
  await client.hooks(1n);
  await client.hooks({ kind: "session", session: 1 });
  await client.hooks({ kind: "pane", session: 1n });
  await client.setHook({ kind: "global_session" }, "session-renamed", Buffer.from("body"));
  const wrongHookResult: string = await client.hooks({ kind: "global_window" });
  const hookMembers = (await client.hooks({ kind: "session", session: 1n })).hooks[0].members;
  if (hookMembers) {
    const wrongArguments: string[] = hookMembers[0].commands[0].arguments;
    void wrongArguments;
  }
  void wrongHookResult;
  const diagnostics = await client.hookDiagnostics();
  diagnostics.discarded = 0n;
  const wrongDiscarded: number = diagnostics.discarded;
  const wrongFailure: string = diagnostics.records[0].error;
  const subject = diagnostics.records[0].subject;
  if (subject.kind === "command") {
    const wrongFlagValues: string[] = subject.flags[0].values;
    void wrongFlagValues;
  }
  void [wrongFailure, wrongDiscarded];
  new ServerConnection("socket", { timeoutMs: "slow" });
  new ServerConnection("socket", { maxPending: "unbounded" });
  new ServerConnection("socket", { requestWorkers: false });
  new ServerConnection("socket", { waitWorkers: "many" });
  await client.sessions({ signal: "abort" });
  await client.createSession("typed", undefined, { timeoutMs: "slow" });
  await client.splitPane(1n, "left_right", undefined, undefined, { signal: 1 });
  await client.subscribeSessions({ timeoutMs: false });
  const wrongClose: number = await client.closeAsync();
  const wrongDisposal: string = await client[Symbol.asyncDispose]();
  await client.renameSession(1, "bad-number-id");
  await client.waitForSignal(1);
  await client.waitForSignal("gate", "soon");
  await client.signalWaitChannel(1);
  await client.lockWaitChannel("gate", undefined, { signal: "abort" });
  await client.unlockWaitChannel(1);
  const wrongWait: string = await client.waitForSignal("gate");
  await client.sessionWindowSelection(1);
  await client.sessionWindowSelection(1n, { signal: "abort" });
  const wrongSelection: string = await client.sessionWindowSelection(1n);
  const selection = await client.sessionWindowSelection(1n);
  const wrongPreviousLink: string = selection.previousLink;
  selection.previousLink = 1n;
  await client.selectLayout(1n, "even_horizontal");
  await client.togglePaneZoom(1);
  await client.windowZoom("bad-window");
  await client.windowLayout("bad-window");
  await client.paneStatus(1);
  await client.windowLayout(1n, { timeoutMs: "slow" });
  await client.paneStatus(1n, { signal: "abort" });
  const wrongWindowLayout: string = await client.windowLayout(1n);
  const wrongPaneStatus: string = await client.paneStatus(1n);
  const status = await client.paneStatus(1n);
  const wrongHistoryBytes: number = status.historyBytes;
  const wrongDead: string = status.dead;
  status.dead = false;
  const layout = await client.windowLayout(1n);
  const wrongLayoutText: bigint = layout.layout;
  layout.visibleLayout = "changed";
  await client.selectPane(1n, "preserve");
  await client.selectPane(1n, null);
  await client.splitPane(1n, "left_right", undefined, "zoom");
  const wrongZoom: string = await client.togglePaneZoom(1n);
  const zoom = await client.windowZoom(1n);
  const wrongZoomPane: string = zoom.pane;
  zoom.pane = 1n;
  await client.nextLayout(1);
  await client.previousLayout("bad-window");
  await client.resizePaneTo(1, 30, 8);
  await client.resizePaneTo(1n, "wide", 8);
  await client.resizePaneTo(1n, 30, "tall");
  const wrongSize: string = await client.resizePaneTo(1n, 30, 8);
  const wrongLayout: string = await client.nextLayout(1n);
  await client.setWindowOption(1, "mode-keys", "vi");
  await client.windowOptions("bad-window");
  await client.enterCopyMode(1);
  await client.moveCopyCursor(1n, "line_start", 2);
  await client.moveCopyCursorTo(1n, "right");
  await client.scrollCopyMode(1n, "page-up");
  await client.copySelection(1n, "cancel");
  const wrongCopy: string = await client.copyMode(1n);
  const stream = await client.subscribeSessions();
  await stream.next({ timeoutMs: "bad-timeout" });
  const wrong: string = await client.sessions();
  client.absentExport();
  console.log(wrong);
  console.log(wrongCopy);
  console.log(wrongLayout);
  console.log(wrongSize);
  console.log(wrongZoom);
  console.log(wrongZoomPane);
  console.log(wrongClose);
  console.log(wrongDisposal);
  console.log(wrongWindowLayout, wrongPaneStatus, wrongHistoryBytes, wrongDead, wrongLayoutText);
  console.log(wrongSelection, wrongPreviousLink);
  console.log(wrongWait);
}
void consumer;

/** Reject unsupported or reassigned native request effect classifications. */
function effects(error: TmuxError): void {
  const unsupported: "rolled_back" = error.effects;
  error.effects = "none";
  void unsupported;
}
void effects;

/** Reject cross-source evidence and narrowed or reassigned revision fields. */
function copySource(source: CopyModeSource): void {
  const wrongRevision: number = source.revision;
  source.revision = 1n;
  if (source.kind === "program_history") {
    console.log(source.prefixDiscarded);
  } else {
    console.log(source.historyLines, source.alternateScreen, source.historyGap);
  }
  void wrongRevision;
}
void copySource;
