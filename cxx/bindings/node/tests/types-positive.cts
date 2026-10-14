import {
  ServerConnection,
  type CopyModeSnapshot,
  type CopyModeStateSnapshot,
  type CopyPosition,
  type CopySelectionSnapshot,
  type PaneSnapshot,
  type PaneTextSnapshot,
  type PasteBufferSnapshot,
  type SessionEventStream,
  type SessionEventStreamItem,
  type SessionSnapshot,
  type StockConnectionCompatibility,
  type WindowSnapshot,
  type WindowOptionsSnapshot,
  type WindowZoomSnapshot,
} from "tmux-cxx";

/** Exercise promise results, byte arrays, bigint identities, and session values. */
async function consumer(client: ServerConnection): Promise<SessionSnapshot> {
  const session: SessionSnapshot = await client.createSession("typed", "/bin/sh");
  const pane: bigint = session.pane;
  await client.sendPaneInput(pane, Buffer.from("printf ok\\n\n"));
  const output: Buffer = await client.readPaneOutput(pane);
  const text: PaneTextSnapshot = await client.readPaneText(pane);
  const row: string = text.lines[0];
  const sessions: SessionSnapshot[] = await client.sessions();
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
