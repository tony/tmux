import { afterEach, expect, test } from "vitest";
import tmux from "tmux-cxx";
import { spawn, type ChildProcess } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

let process: ChildProcess | undefined;
let directory: string | undefined;
const { ServerConnection } = tmux;

/** Stop the owned daemon and remove only its temporary socket directory. */
async function disposeServer(): Promise<void> {
  if (process && process.exitCode === null) {
    const exited = new Promise<number | null>(
      /** Subscribe before signalling so a fast exit cannot be missed. */
      (resolve) => {
        process?.once("exit", resolve);
      },
    );
    process.kill("SIGTERM");
    const code = await exited;
    if (code !== 0) throw new Error(`owned daemon exited with status ${code}`);
  }
  if (directory) rmSync(directory, { recursive: true });
}
afterEach(disposeServer);

/** Observe explicit readiness and reject startup failure without polling. */
function awaitServerReady(child: ChildProcess): Promise<void> {
  return new Promise(
    /** Install readiness, failure, and exit handlers before awaiting startup. */
    (resolve, reject) => {
      const ready = child.stdio[3];
      if (!ready) {
        reject(new Error("owned daemon has no readiness pipe"));
        return;
      }
      /** Remove startup subscriptions once readiness or failure is known. */
      function cleanup(): void {
        child.off("exit", exited);
        child.off("error", failed);
        ready?.off("data", signalled);
      }
      /** Reject a child that exits before its readiness byte arrives. */
      function exited(code: number | null): void {
        cleanup();
        reject(new Error(`owned daemon exited before readiness: ${code}`));
      }
      /** Preserve a process-start failure and detach startup subscriptions. */
      function failed(error: Error): void {
        cleanup();
        reject(error);
      }
      /** Validate the daemon's readiness byte before admitting requests. */
      function signalled(data: Buffer): void {
        cleanup();
        if (data.equals(Buffer.from("R"))) resolve();
        else reject(new Error("invalid daemon readiness byte"));
      }
      child.once("exit", exited);
      child.once("error", failed);
      ready.once("data", signalled);
    },
  );
}

/** Pass fixture runtime settings without injecting ASan into the daemon's shell programs. */
function serverEnvironment(): Record<string, string> {
  const allowed = new Set([
    "PATH",
    "TMPDIR",
    "LANG",
    "LC_ALL",
    "TERM",
    "LD_LIBRARY_PATH",
    "ASAN_SYMBOLIZER_PATH",
    "ASAN_OPTIONS",
    "UBSAN_OPTIONS",
    "LSAN_OPTIONS",
  ]);
  const environment: Record<string, string> = {};
  for (const [name, value] of Object.entries(globalThis.process.env)) {
    if (value !== undefined && (allowed.has(name) || name.startsWith("TMUX_CXX_"))) {
      environment[name] = value;
    }
  }
  return environment;
}

/** Exercise live PTY bytes, structured errors, and persistent session ownership. */
async function serverOperations(): Promise<void> {
  directory = mkdtempSync(join(tmpdir(), "tmux-cxx-node-"));
  const socket = join(directory, "server");
  const daemon = globalThis.process.env.TMUX_CXX_DAEMON;
  if (!daemon) throw new Error("TMUX_CXX_DAEMON is required");
  process = spawn(daemon, ["serve", "--socket", socket, "--ready-fd", "3"], {
    stdio: ["ignore", "pipe", "pipe", "pipe"],
    env: serverEnvironment(),
  });
  await awaitServerReady(process);
  const client = new ServerConnection(socket);
  const startup = await client.startupConfiguration();
  expect(startup.phase).toBe("disabled");
  expect(startup.causes).toEqual([]);
  expect(startup.causesTruncated).toBe(false);
  expect(startup.serverInstance).toMatch(/^[0-9a-f]{32}$/);
  const initialOptions = await client.windowOptions(null);
  expect(initialOptions).toMatchObject({ window: null, modeKeys: "emacs", revision: 0n });
  expect(initialOptions.serverInstance).toMatch(/^[0-9a-f]{32}$/);
  const session = await client.createSession("node", "/bin/sh");
  expect(typeof session.id).toBe("bigint");
  expect((await client.copyMode(session.pane)).mode).toBeNull();
  await expect(client.copyMode(0n)).rejects.toMatchObject({ code: "invalid_argument" });
  const observation = await client.observeSessions();
  expect(
    observation.sessions.map(
      /** Compare copied session identities at the observation boundary. */
      (value) => value.id,
    ),
  ).toEqual([session.id]);
  expect(observation.nextEvent.serverInstance).toMatch(/^[0-9a-f]{32}$/);
  expect(initialOptions.serverInstance).toBe(observation.nextEvent.serverInstance);
  await client.setWindowOption(null, "mode-keys", "vi");
  expect(await client.windowOptions(session.window)).toMatchObject({
    window: session.window,
    modeKeys: "vi",
    serverInstance: initialOptions.serverInstance,
  });
  await client.setWindowOption(session.window, "mode-keys", "emacs");
  const overriddenOptions = await client.windowOptions(session.window);
  await client.setWindowOption(session.window, "mode-keys", "emacs");
  expect((await client.windowOptions(session.window)).revision).toBe(overriddenOptions.revision);
  await expect(
    client.setWindowOption(session.window, "mode-keys", "invalid"),
  ).rejects.toMatchObject({
    code: "invalid_argument",
    operation: "window.set_option",
  });
  await expect(client.windowOptions(0n)).rejects.toMatchObject({ code: "invalid_argument" });
  await expect(client.windowOptions(99999n)).rejects.toMatchObject({
    code: "not_found",
    operation: "window.options",
  });
  await expect(client.setWindowOption(99999n, "mode-keys", "vi")).rejects.toMatchObject({
    code: "not_found",
    operation: "window.set_option",
  });
  await expect(client.setWindowOption(session.window, "prefix", "C-a")).rejects.toMatchObject({
    code: "invalid_argument",
  });
  expect(observation.nextEvent.nextSequence).toBeGreaterThanOrEqual(1n);
  await client.renameSession(session.id, "renamed");
  const changes = await client.readSessionEvents(observation.nextEvent);
  expect(changes.nextCursor.nextSequence).toBe(observation.nextEvent.nextSequence + 1n);
  expect(changes.records).toHaveLength(1);
  expect(changes.records[0].sequence).toBe(observation.nextEvent.nextSequence);
  expect(changes.records[0].event).toMatchObject({
    kind: "session_renamed",
    session: session.id,
    name: "renamed",
  });
  const pendingChanges = client.waitSessionEvents(changes.nextCursor, 500);
  await client.renameSession(session.id, "renamed-after-wait");
  expect((await pendingChanges).records[0].event).toMatchObject({
    kind: "session_renamed",
    session: session.id,
    name: "renamed-after-wait",
  });
  const stream = await client.subscribeSessions();
  expect(
    stream.initial.sessions.map(
      /** Compare stream-baseline session identities. */
      (value) => value.id,
    ),
  ).toEqual([session.id]);
  await expect(stream.next({ timeoutMs: 0 })).rejects.toThrow(
    new RangeError("timeoutMs must be an integer from 1 through 750"),
  );
  await expect(stream.next({ timeoutMs: 751 })).rejects.toThrow(
    new RangeError("timeoutMs must be an integer from 1 through 750"),
  );
  const nextEvent = stream.next({ timeoutMs: 500 });
  await expect(stream.next({ timeoutMs: 500 })).rejects.toThrow(
    "SessionEventStream already has a pending read",
  );
  await client.renameSession(session.id, "renamed-through-stream");
  expect(await nextEvent).toMatchObject({
    kind: "event",
    event: { kind: "session_renamed", name: "renamed-through-stream" },
  });
  const iterator = stream.events()[Symbol.asyncIterator]();
  const iterated = iterator.next();
  await client.renameSession(session.id, "renamed-through-iterator");
  expect(await iterated).toMatchObject({
    done: false,
    value: {
      kind: "event",
      event: { kind: "session_renamed", name: "renamed-through-iterator" },
    },
  });
  stream.close();
  await expect(stream.next({ timeoutMs: 500 })).rejects.toMatchObject({ code: "closed" });
  const cancellable = await client.subscribeSessions();
  const cancellation = new AbortController();
  const cancellationReason = new Error("cancel session observation");
  const cancelled = cancellable.next({ timeoutMs: 500, signal: cancellation.signal });
  cancellation.abort(cancellationReason);
  await expect(cancelled).rejects.toBe(cancellationReason);
  expect((await client.sessions())[0].name).toBe("renamed-through-iterator");
  await client.sendPaneInput(session.pane, Buffer.from("printf 'node-%s\\n' 'pty-token'\n"));
  expect(
    (await client.waitPaneOutput(session.pane, Buffer.from("node-pty-token"), 500)).includes(
      Buffer.from("node-pty-token"),
    ),
  ).toBe(true);
  await expect(client.renameSession(99999n, "stale")).rejects.toMatchObject({
    name: "TmuxError",
    code: "not_found",
    operation: "session.rename",
  });
  await expect(client.renameSession(0n, "missing")).rejects.toMatchObject({
    name: "TmuxError",
    code: "not_found",
    operation: "session.rename",
  });
  await expect(client.stockClientCompatibility(99999n)).rejects.toMatchObject({
    name: "TmuxError",
    code: "not_found",
    operation: "client.read_stock_compatibility",
  });
  const binary = await client.createSession("bytes", "printf '\\377\\000binary-end'; exec cat");
  const output = await client.waitPaneOutput(binary.pane, Buffer.from("binary-end"), 500);
  expect(Buffer.isBuffer(output)).toBe(true);
  expect(output.includes(Buffer.from([0xff, 0x00, ...Buffer.from("binary-end")]))).toBe(true);
  const text = await client.readPaneText(binary.pane);
  expect(text.pane).toBe(binary.pane);
  expect(text.serverInstance).toMatch(/^[0-9a-f]{32}$/);
  expect(text.lines[0]).toContain("binary-end");
  expect(text.complete).toBe(true);
  expect(typeof text.revision).toBe("bigint");
  const splitSession = await client.createSession("split", "/bin/cat");
  const split = await client.splitPane(
    splitSession.pane,
    "left_right",
    "printf 'right-ready\\n'; exec sh",
  );
  expect(
    (await client.panes(splitSession.window)).map(
      /** Materialize exact pane geometry independently of the live window tree. */
      (pane) => [pane.id, pane.left, pane.columns, pane.active],
    ),
  ).toEqual([
    [splitSession.pane, 0, 40, false],
    [split.id, 41, 39, true],
  ]);
  expect(
    (await client.waitPaneOutput(split.id, Buffer.from("right-ready"), 500)).includes(
      Buffer.from("right-ready"),
    ),
  ).toBe(true);
  expect(await client.selectPane(splitSession.pane)).toMatchObject({
    id: splitSession.pane,
    active: true,
  });
  expect(
    (await client.panes(splitSession.window)).map(
      /** Observe selection through copied pane values. */
      (pane) => pane.active,
    ),
  ).toEqual([true, false]);
  const resized = await client.resizePane(split.id, "left", 5);
  expect(resized).toMatchObject({ id: split.id, left: 36, columns: 44, active: false });
  expect((await client.resizePane(split.id, "left", 0)).revision).toBe(resized.revision);
  expect(
    /** Reject a nonintegral count before admitting a resize operation. */
    () => client.resizePane(split.id, "right", Number.NaN),
  ).toThrow(RangeError);
  expect((await client.window(splitSession.window)).revision).toBe(resized.revision);
  expect(typeof client.selectLayout).toBe("function");
  const third = await client.splitPane(split.id, "top_bottom", "/bin/cat");
  const mirrored = await client.selectLayout(splitSession.window, "main-vertical-mirrored");
  const mirroredPanes = await client.panes(splitSession.window);
  expect(
    mirroredPanes.map(
      /** Compare logical pane order independently of mirrored screen position. */
      (pane) => pane.id,
    ),
  ).toEqual([splitSession.pane, split.id, third.id]);
  expect(mirroredPanes[0].left).toBeGreaterThan(mirroredPanes[1].left);
  expect(mirrored.pane).toBe(third.id);
  const inserted = await client.splitPane(splitSession.pane, "top_bottom", "/bin/cat");
  expect(
    (await client.panes(splitSession.window)).map(
      /** Keep insertion after the target in logical pane order after mirroring. */
      (pane) => pane.id,
    ),
  ).toEqual([splitSession.pane, inserted.id, split.id, third.id]);
  const arranged = await client.selectLayout(splitSession.window, "even-horizontal");
  expect(arranged.pane).toBe(inserted.id);
  await client.resizePane(splitSession.pane, "right", 3);
  const restored = await client.selectLayout(splitSession.window, "even-horizontal");
  expect(restored.revision).toBeGreaterThan(arranged.revision);
  expect(
    (await client.panes(splitSession.window)).map(
      /** Observe the preset's reset of manually changed column allocations. */
      (pane) => pane.columns,
    ),
  ).toEqual([20, 19, 19, 19]);
  expect((await client.selectLayout(splitSession.window, "even-horizontal")).revision).toBe(
    restored.revision,
  );
  expect(
    /** Reject an out-of-range identity before queuing layout mutation. */
    () => client.selectLayout(1n << 64n, "tiled"),
  ).toThrow(RangeError);
  expect((await client.window(splitSession.window)).revision).toBe(restored.revision);
  await client.sendPaneInput(split.id, Buffer.from("printf 'layout-%s\\n' 'node-pty'\n"));
  expect(
    (await client.waitPaneOutput(split.id, Buffer.from("layout-node-pty"))).includes(
      Buffer.from("layout-node-pty"),
    ),
  ).toBe(true);
  await client.killSession(splitSession.id);
  await expect(client.selectLayout(splitSession.window, "tiled")).rejects.toMatchObject({
    code: "not_found",
  });
  const pasteBytes = Buffer.from([0x62, 0x00, 0xff]);
  await client.pasteTopBuffer(session.pane);
  expect(await client.addPasteBuffer(Buffer.alloc(0))).toBeNull();
  expect(await client.pasteBuffers()).toEqual([]);
  const automaticCommand = Buffer.from("printf 'automatic-%s\\n' 'node-paste'\n");
  const automatic = await client.addPasteBuffer(automaticCommand);
  expect(automatic).toMatchObject({
    name: "buffer0",
    byteCount: automaticCommand.length,
    automatic: true,
  });
  expect(typeof automatic?.revision).toBe("bigint");
  await client.setPasteBuffer("node-binary", pasteBytes);
  expect(await client.readPasteBuffer("node-binary")).toEqual(pasteBytes);
  expect(await client.pasteBuffers()).toEqual([
    expect.objectContaining({ name: "node-binary", automatic: false }),
    automatic,
  ]);
  await client.pasteTopBuffer(session.pane);
  expect(
    (await client.waitPaneOutput(session.pane, Buffer.from("automatic-node-paste"))).includes(
      Buffer.from("automatic-node-paste"),
    ),
  ).toBe(true);
  const pasteCommand = Buffer.from("printf 'node-paste-%s\\n' 'token'\n");
  await client.setPasteBuffer("node-command", pasteCommand);
  await client.pasteBufferIntoPane("node-command", session.pane);
  expect(
    (await client.waitPaneOutput(session.pane, Buffer.from("node-paste-token"), 500)).includes(
      Buffer.from("node-paste-token"),
    ),
  ).toBe(true);
  await client.deletePasteBuffer("node-binary");
  await expect(client.readPasteBuffer("node-binary")).rejects.toMatchObject({
    code: "not_found",
    operation: "paste_buffer.read",
  });
  const automaticBinary = await client.addPasteBuffer(pasteBytes);
  if (automaticBinary === null) {
    throw new Error("Nonempty automatic buffer input returned no metadata");
  }
  expect(await client.readPasteBuffer(automaticBinary.name)).toEqual(pasteBytes);
  const shared = await client.createSession("shared", "/bin/cat");
  expect((await client.windowOptions(shared.window)).modeKeys).toBe("vi");
  await expect(client.linkWindow(session.window, shared.id, 2147483648)).rejects.toMatchObject({
    code: "invalid_argument",
    operation: "window.link",
  });
  await expect(
    client.waitPaneOutput(session.pane, Buffer.from("missing"), 751),
  ).rejects.toMatchObject({
    code: "invalid_argument",
    operation: "pane.wait_output",
  });
  const link = await client.linkWindow(session.window, shared.id, 7);
  expect(link).toMatchObject({ session: shared.id, window: session.window, index: 7 });
  const renamedWindow = await client.renameWindow(link.window, "node:shared.1");
  expect(renamedWindow).toMatchObject({ id: session.window, name: "node:shared.1" });
  expect((await client.window(session.window)).name).toBe("node:shared.1");
  expect((await client.nextWindow(shared.id)).link).toBe(link.id);
  expect((await client.nextWindow(shared.id)).link).toBe(shared.link);
  expect((await client.previousWindow(shared.id)).link).toBe(link.id);
  expect((await client.previousWindow(shared.id)).link).toBe(shared.link);
  await expect(client.previousWindow(99999n)).rejects.toMatchObject({
    code: "not_found",
    operation: "window.previous",
  });
  await expect(client.renameWindow(link.window, "invalid\n")).rejects.toMatchObject({
    code: "invalid_argument",
    operation: "window.rename",
  });
  expect(
    (await client.windowLinks(shared.id)).map(
      /** Compare ordered indices owned by the destination session. */
      (membership) => membership.index,
    ),
  ).toEqual([0, 7]);
  const createdWindow = await client.createWindow(shared.id, 9, "node-window", "/bin/cat");
  expect(createdWindow).toMatchObject({ session: shared.id, index: 9 });
  const selectedWindow = await client.selectWindow(createdWindow.id);
  expect(selectedWindow).toMatchObject({
    id: shared.id,
    link: createdWindow.id,
    window: createdWindow.window,
  });
  const newPane = (await client.window(createdWindow.window)).pane;
  await client.sendPaneInput(newPane, Buffer.from("node-window-pty\n"));
  expect(
    (await client.waitPaneOutput(newPane, Buffer.from("node-window-pty"))).includes(
      Buffer.from("node-window-pty"),
    ),
  ).toBe(true);
  await expect(client.createWindow(shared.id, 9, "rejected")).rejects.toMatchObject({
    code: "duplicate_index",
    operation: "window.create",
  });
  await client.unlinkWindow(createdWindow.id);
  await expect(client.selectWindow(createdWindow.id)).rejects.toMatchObject({
    code: "not_found",
    operation: "window.select",
  });
  const copySession = await client.createSession("node-copy-mode", "/bin/cat");
  await client.setWindowOption(copySession.window, "mode-keys", "emacs");
  await client.sendPaneInput(copySession.pane, Buffer.from("abc\n"));
  await client.waitPaneOutput(copySession.pane, Buffer.from("abc\r\n"));
  await client.enterCopyMode(copySession.pane);
  const frozenCopy = await client.copyMode(copySession.pane);
  expect(frozenCopy.serverInstance).toBe(initialOptions.serverInstance);
  if (frozenCopy.mode === null) throw new Error("copy mode entry returned inactive state");
  if (frozenCopy.mode.source.kind !== "program_history")
    throw new Error("copy entry lost program provenance");
  expect(frozenCopy.mode.source).toMatchObject({
    complete: true,
    alternateScreen: false,
    historyGap: false,
  });
  expect(typeof frozenCopy.mode.source.revision).toBe("bigint");
  expect(frozenCopy.mode.source).not.toHaveProperty("prefixDiscarded");
  expect(frozenCopy.mode.lines[0]).toMatch(/^abc/);
  await client.moveCopyCursorTo(copySession.pane, "history_start");
  await client.moveCopyCursorTo(copySession.pane, "line_start");
  await client.beginCopySelection(copySession.pane);
  await client.moveCopyCursor(copySession.pane, "right", 2);
  const selectedCopy = await client.copyMode(copySession.pane);
  if (selectedCopy.mode === null) throw new Error("copy selection lost its mode");
  expect(selectedCopy.mode.selection).toMatchObject({
    anchor: { row: 0, column: 0 },
    end: { row: 0, column: 2 },
  });
  await client.moveCopyCursor(copySession.pane, "right", 0);
  expect((await client.copyMode(copySession.pane)).displayRevision).toBe(
    selectedCopy.displayRevision,
  );
  expect(
    /** Reject a nonintegral navigation count before queuing native cursor movement. */
    () => client.moveCopyCursor(copySession.pane, "right", Number.NaN),
  ).toThrow(RangeError);
  await client.enterCopyMode(copySession.pane);
  expect((await client.copyMode(copySession.pane)).displayRevision).toBe(
    selectedCopy.displayRevision,
  );
  await client.sendPaneInput(copySession.pane, Buffer.from("node-hidden-output\n"));
  await client.waitPaneOutput(copySession.pane, Buffer.from("node-hidden-output\r\n"));
  const retainedCopy = await client.copyMode(copySession.pane);
  expect(retainedCopy).toEqual(selectedCopy);
  if (retainedCopy.mode === null || retainedCopy.mode.source.kind !== "program_history")
    throw new Error("frozen view lost program provenance");
  expect((await client.readPaneText(copySession.pane)).revision).toBeGreaterThan(
    retainedCopy.mode.source.revision,
  );
  await client.setWindowOption(copySession.window, "mode-keys", "vi");
  const liveKeysCopy = await client.copyMode(copySession.pane);
  expect(liveKeysCopy.mode).toMatchObject({ modeKeys: "vi", highlightKeys: "emacs" });
  const copied = await client.copySelection(copySession.pane, "keep_selection");
  if (copied === null) throw new Error("nonempty copy returned no automatic buffer");
  expect(copied).toMatchObject({ automatic: true, byteCount: 3 });
  expect(await client.readPasteBuffer(copied.name)).toEqual(Buffer.from("abc"));
  await client.clearCopySelection(copySession.pane);
  expect((await client.copyMode(copySession.pane)).mode?.selection).toBeNull();
  await client.beginCopySelection(copySession.pane);
  const defaultCopy = await client.copySelection(copySession.pane);
  if (defaultCopy === null) throw new Error("vi default copy returned no buffer");
  expect(await client.readPasteBuffer(defaultCopy.name)).toEqual(Buffer.from("c"));
  expect((await client.copyMode(copySession.pane)).mode?.selection).toBeNull();
  await client.scrollCopyMode(copySession.pane, "line_up");
  await client.beginCopySelection(copySession.pane);
  const copiedCell = await client.copySelection(copySession.pane, "cancel_mode");
  if (copiedCell === null) throw new Error("vi stationary selection returned no buffer");
  expect(await client.readPasteBuffer(copiedCell.name)).toEqual(Buffer.from("c"));
  expect((await client.copyMode(copySession.pane)).mode).toBeNull();
  await client.cancelCopyMode(copySession.pane);
  await client.enterCopyMode(copySession.pane);
  expect(await client.copySelection(copySession.pane, "cancel_mode")).toBeNull();
  expect((await client.copyMode(copySession.pane)).mode).toBeNull();
  await client.killSession(copySession.id);
  await expect(client.copyMode(copySession.pane)).rejects.toMatchObject({
    code: "not_found",
    operation: "pane.copy_mode",
  });
  const zoomSingleton = await client.createSession("zoom-singleton", "/bin/cat");
  const zoomSingleWindow = await client.window(zoomSingleton.window);
  const zoomSingle = await client.togglePaneZoom(zoomSingleton.pane);
  expect(zoomSingle).toMatchObject({
    window: zoomSingleton.window,
    pane: null,
    revision: zoomSingleWindow.revision,
  });
  expect(zoomSingle.serverInstance).toMatch(/^[0-9a-f]{32}$/);
  const zoomSplit = await client.splitPane(zoomSingleton.pane, "left_right", "/bin/cat", true);
  expect((await client.windowZoom(zoomSingleton.window)).pane).toBe(zoomSplit.id);
  expect([zoomSplit.rows, zoomSplit.columns]).toEqual([
    zoomSingleWindow.rows,
    zoomSingleWindow.columns,
  ]);
  const zoomSplitText = await client.readPaneText(zoomSplit.id);
  expect([zoomSplitText.rows, zoomSplitText.columns]).toEqual([
    zoomSingleWindow.rows,
    zoomSingleWindow.columns,
  ]);
  await client.splitPane(zoomSplit.id, "top_bottom");
  expect((await client.windowZoom(zoomSingleton.window)).pane).toBeNull();
  expect((await client.panes(zoomSingleton.window)).length).toBe(3);
  const zoomSession = await client.createSession("zoom-shared", "/bin/cat");
  const zoomSecond = await client.splitPane(zoomSession.pane, "left_right", "/bin/cat");
  const zoomThird = await client.splitPane(zoomSecond.id, "top_bottom", "/bin/cat");
  const zoomLinked = await client.createSession("zoom-linked", "/bin/cat");
  const zoomLink = await client.linkWindow(zoomSession.window, zoomLinked.id, 4);
  await client.selectWindow(zoomLink.id);
  const zoomSaved = await client.panes(zoomSession.window);
  const zoomed = await client.togglePaneZoom(zoomSecond.id);
  expect(zoomed).toMatchObject({ window: zoomSession.window, pane: zoomSecond.id });
  expect(await client.windowZoom(zoomLink.window)).toEqual(zoomed);
  expect(zoomed.serverInstance).toBe(zoomSingle.serverInstance);
  const zoomPanes = await client.panes(zoomSession.window);
  expect(
    zoomPanes.map(
      /** Retain every logical pane identity while one is projected fullscreen. */
      (pane) => pane.id,
    ),
  ).toEqual([zoomSession.pane, zoomSecond.id, zoomThird.id]);
  expect(zoomPanes[1]).toMatchObject({ top: 0, left: 0, rows: 24, columns: 80, active: true });
  expect([zoomPanes[0].rows, zoomPanes[0].columns]).toEqual([
    zoomSaved[0].rows,
    zoomSaved[0].columns,
  ]);
  expect([zoomPanes[2].rows, zoomPanes[2].columns]).toEqual([
    zoomSaved[2].rows,
    zoomSaved[2].columns,
  ]);
  const zoomHiddenText = await client.readPaneText(zoomSession.pane);
  expect([zoomHiddenText.rows, zoomHiddenText.columns]).toEqual([
    zoomSaved[0].rows,
    zoomSaved[0].columns,
  ]);
  await client.sendPaneInput(zoomSession.pane, Buffer.from("hidden-zoom-program\n"));
  await client.waitPaneOutput(zoomSession.pane, Buffer.from("hidden-zoom-program"));
  await client.selectPane(zoomSecond.id);
  await client.selectPane(zoomSecond.id, true);
  expect((await client.windowZoom(zoomSession.window)).revision).toBe(zoomed.revision);
  expect((await client.selectPane(zoomThird.id, true)).active).toBe(true);
  expect((await client.windowZoom(zoomSession.window)).pane).toBe(zoomThird.id);
  await client.selectPane(zoomSession.pane, undefined);
  expect((await client.windowZoom(zoomSession.window)).pane).toBeNull();
  await client.selectPane(zoomSecond.id, true);
  expect((await client.windowZoom(zoomSession.window)).pane).toBeNull();
  await client.togglePaneZoom(zoomSecond.id);
  expect((await client.togglePaneZoom(zoomSession.pane)).pane).toBeNull();
  expect((await client.window(zoomSession.window)).pane).toBe(zoomSecond.id);
  const zoomRestored = await client.panes(zoomSession.window);
  expect(
    zoomRestored.map(
      /** Restore saved pane rectangles after the zoom projection ends. */
      (pane) => [pane.top, pane.left, pane.rows, pane.columns],
    ),
  ).toEqual(
    zoomSaved.map(
      /** Compare retained rectangles independently of changed metadata revisions. */
      (pane) => [pane.top, pane.left, pane.rows, pane.columns],
    ),
  );
  expect(
    /** Reject malformed preservation flags before queuing shared selection. */
    () => {
      Reflect.apply(client.selectPane.bind(client), undefined, [zoomSecond.id, "preserve"]);
    },
  ).toThrow(TypeError);
  expect(
    /** Reject malformed new-pane zoom flags before queuing program creation. */
    () => {
      Reflect.apply(client.splitPane.bind(client), undefined, [
        zoomSecond.id,
        "left_right",
        "/bin/cat",
        1,
      ]);
    },
  ).toThrow(TypeError);
  await client.killSession(zoomSession.id);
  expect((await client.windowZoom(zoomLink.window)).pane).toBeNull();
  await client.killSession(zoomLinked.id);
  await expect(client.togglePaneZoom(zoomSecond.id)).rejects.toMatchObject({
    code: "not_found",
    operation: "pane.toggle_zoom",
  });
  await expect(client.windowZoom(zoomSession.window)).rejects.toMatchObject({
    code: "not_found",
    operation: "window.zoom",
  });
  await client.killSession(zoomSingleton.id);
  const resizeUntouched = await client.window(session.window);
  const resizeSession = await client.createSession("resize-absolute", "/bin/cat");
  const resizeTarget = await client.splitPane(resizeSession.pane, "left_right", "/bin/cat");
  const resizeThird = await client.splitPane(resizeTarget.id, "top_bottom", "/bin/cat");
  await client.selectLayout(resizeSession.window, "main-horizontal");
  await client.selectPane(resizeSession.pane);
  const resizedWidth = await client.resizePaneTo(resizeTarget.id, 30);
  expect(resizedWidth).toMatchObject({
    id: resizeTarget.id,
    window: resizeSession.window,
    columns: 30,
    active: false,
  });
  const resizedHeight = await client.resizePaneTo(resizeTarget.id, null, 8);
  expect(resizedHeight).toMatchObject({ columns: 30, rows: 8 });
  const resizedBoth = await client.resizePaneTo(resizeTarget.id, 35, 10);
  expect(resizedBoth).toMatchObject({ columns: 35, rows: 10 });
  expect((await client.resizePaneTo(resizeTarget.id, 35, 10)).revision).toBe(resizedBoth.revision);
  expect((await client.resizePaneTo(resizeTarget.id, undefined, 10)).revision).toBe(
    resizedBoth.revision,
  );
  await client.enterCopyMode(resizeTarget.id);
  await client.beginCopySelection(resizeTarget.id);
  const resizeFrozen = await client.copyMode(resizeTarget.id);
  expect(resizeFrozen.mode?.selection).toMatchObject({ anchor: { row: 0, column: 0 } });
  expect((await client.resizePaneTo(resizeTarget.id, null, 10)).revision).toBe(
    resizedBoth.revision,
  );
  expect(await client.copyMode(resizeTarget.id)).toEqual(resizeFrozen);
  await expect(client.resizePaneTo(resizeTarget.id)).rejects.toMatchObject({
    code: "invalid_argument",
  });
  await expect(client.resizePaneTo(resizeTarget.id, null, undefined)).rejects.toMatchObject({
    code: "invalid_argument",
  });
  await expect(client.resizePaneTo(resizeTarget.id, 0, 10)).rejects.toMatchObject({
    code: "invalid_argument",
  });
  await expect(client.resizePaneTo(resizeTarget.id, 35, 0)).rejects.toMatchObject({
    code: "invalid_argument",
  });
  await expect(client.resizePaneTo(resizeTarget.id, 2 ** 31, 10)).rejects.toMatchObject({
    code: "invalid_argument",
  });
  expect(
    /** Reject nonintegral dimensions before admitting native mutation. */
    () => client.resizePaneTo(resizeTarget.id, Number.NaN, 10),
  ).toThrow(RangeError);
  expect(
    /** Reject a negative dimension before queuing a native request. */
    () => client.resizePaneTo(resizeTarget.id, 35, -1),
  ).toThrow(RangeError);
  expect(
    /** Exercise malformed runtime input without widening the public declaration. */
    () => {
      Reflect.apply(client.resizePaneTo.bind(client), undefined, [resizeTarget.id, "wide", 10]);
    },
  ).toThrow(TypeError);
  expect(await client.copyMode(resizeTarget.id)).toEqual(resizeFrozen);
  expect(await client.window(session.window)).toEqual(resizeUntouched);
  expect((await client.window(resizeSession.window)).pane).toBe(resizeSession.pane);
  expect(
    (await client.panes(resizeSession.window)).map(
      /** Keep logical pane identities during absolute border movement. */
      (pane) => pane.id,
    ),
  ).toEqual([resizeSession.pane, resizeTarget.id, resizeThird.id]);
  await client.nextLayout(resizeSession.window);
  const resizeMirrored = await client.panes(resizeSession.window);
  expect(resizeMirrored[0].top).toBeGreaterThan(resizeMirrored[1].top);
  expect(resizeMirrored[0].active).toBe(true);
  expect(resizeMirrored[1].active).toBe(false);
  await client.killSession(resizeSession.id);
  await expect(client.resizePaneTo(resizeTarget.id, 30, 8)).rejects.toMatchObject({
    code: "not_found",
    operation: "pane.resize_to",
  });
  const cycleSession = await client.createSession("layout-cycle", "/bin/cat");
  const cycleLinked = await client.createSession("layout-cycle-linked", "/bin/cat");
  const cycleLink = await client.linkWindow(cycleSession.window, cycleLinked.id, 4);
  await client.selectWindow(cycleLink.id);
  const cycleSelected = await client.selectLayout(cycleSession.window, "even-horizontal");
  await client.sendPaneInput(cycleSession.pane, Buffer.from("cycle\n"));
  await client.waitPaneOutput(cycleSession.pane, Buffer.from("cycle\r\n"));
  await client.enterCopyMode(cycleSession.pane);
  await client.moveCopyCursorTo(cycleSession.pane, "history_start");
  await client.moveCopyCursorTo(cycleSession.pane, "line_start");
  await client.beginCopySelection(cycleSession.pane);
  await client.moveCopyCursor(cycleSession.pane, "right");
  const cycleFrozen = await client.copyMode(cycleSession.pane);
  expect(cycleFrozen.mode).not.toBeNull();
  expect(cycleFrozen.mode?.selection).toMatchObject({ end: { column: 1 } });
  const cycleNext = await client.nextLayout(cycleSession.window);
  expect(cycleNext.id).toBe(cycleSession.window);
  expect(cycleNext.pane).toBe(cycleSession.pane);
  expect([cycleNext.rows, cycleNext.columns]).toEqual([cycleSelected.rows, cycleSelected.columns]);
  expect(cycleNext.revision).toBeGreaterThan(cycleSelected.revision);
  const cycleRestored = await client.previousLayout(cycleSession.window);
  expect(cycleRestored.revision).toBeGreaterThan(cycleNext.revision);
  expect((await client.selectLayout(cycleSession.window, "even-horizontal")).revision).toBe(
    cycleRestored.revision,
  );
  expect(await client.copyMode(cycleSession.pane)).toEqual(cycleFrozen);
  expect((await client.windowLinks(cycleLinked.id))[1].window).toBe(cycleSession.window);
  const cycleSecond = await client.splitPane(cycleSession.pane, "top_bottom", "/bin/cat");
  await client.selectPane(cycleSession.pane);
  await client.nextLayout(cycleSession.window);
  const cycleHorizontal = await client.previousLayout(cycleSession.window);
  let cycleWrapped = cycleHorizontal;
  for (let index = 0; index < 7; ++index) {
    // oxlint-disable-next-line no-await-in-loop -- Each cycle depends on the preceding window intent.
    cycleWrapped = await client.nextLayout(cycleSession.window);
    expect(cycleWrapped.id).toBe(cycleSession.window);
    expect(cycleWrapped.pane).toBe(cycleSession.pane);
  }
  expect(cycleWrapped.revision).toBeGreaterThan(cycleHorizontal.revision);
  const cyclePanes = await client.panes(cycleSession.window);
  expect(
    cyclePanes.map(
      /** Retain logical identities while cycling physical layouts. */
      (pane) => pane.id,
    ),
  ).toEqual([cycleSession.pane, cycleSecond.id]);
  expect(cyclePanes[0].active).toBe(true);
  expect(cyclePanes[1].active).toBe(false);
  expect(cyclePanes[0].top).toBe(cyclePanes[1].top);
  expect(cyclePanes[0].left).toBeLessThan(cyclePanes[1].left);
  await client.killSession(cycleLinked.id);
  expect((await client.previousLayout(cycleSession.window)).id).toBe(cycleSession.window);
  await client.killSession(cycleSession.id);
  await expect(client.nextLayout(cycleSession.window)).rejects.toMatchObject({
    code: "not_found",
    operation: "window.next_layout",
  });
  await expect(client.previousLayout(cycleSession.window)).rejects.toMatchObject({
    code: "not_found",
    operation: "window.previous_layout",
  });
  client.close();
  await expect(client.togglePaneZoom(session.pane)).rejects.toMatchObject({
    code: "closed",
    operation: "pane.toggle_zoom",
  });
  await expect(client.windowZoom(session.window)).rejects.toMatchObject({
    code: "closed",
    operation: "window.zoom",
  });
  await expect(client.resizePaneTo(session.pane, 30)).rejects.toMatchObject({
    code: "closed",
    operation: "pane.resize_to",
  });
  await expect(client.nextLayout(session.window)).rejects.toMatchObject({
    code: "closed",
    operation: "window.next_layout",
  });
  await expect(client.enterCopyMode(session.pane)).rejects.toMatchObject({
    code: "closed",
    operation: "pane.enter_copy_mode",
  });
  await expect(client.selectLayout(session.window, "tiled")).rejects.toMatchObject({
    code: "closed",
  });
  const observer = new ServerConnection(socket);
  expect((await observer.sessions())[0].id).toBe(session.id);
  expect((await observer.windowOptions(session.window)).modeKeys).toBe("emacs");
  const retainedOptions = await observer.windowOptions(session.window);
  await observer.setWindowOption(null, "mode-keys", "emacs");
  expect((await observer.windowOptions(shared.window)).modeKeys).toBe("emacs");
  expect((await observer.windowOptions(session.window)).revision).toBe(retainedOptions.revision);
  await observer.killSession(session.id);
  expect((await observer.window(session.window)).pane).toBe(session.pane);
  await observer.unlinkWindow(shared.link);
  expect(
    (await observer.sessions()).find(
      /** Select the destination session retaining the shared pane. */
      (value) => value.id === shared.id,
    )?.pane,
  ).toBe(session.pane);
  await observer.unlinkWindow(link.id);
  await expect(observer.window(session.window)).rejects.toMatchObject({ code: "not_found" });
  await expect(observer.windowOptions(session.window)).rejects.toMatchObject({ code: "not_found" });
  await expect(observer.renameSession(session.id, "deleted")).rejects.toThrow(
    "session no longer exists",
  );
  observer.close();
  await expect(observer.windowOptions(null)).rejects.toMatchObject({ code: "closed" });
}
test("Node controls real PTY state and disposing preserves the session", serverOperations);

/** Explicit undefined uses copy defaults while zero and invalid values retain their contracts. */
async function copyDefaults(): Promise<void> {
  directory = mkdtempSync(join(tmpdir(), "tmux-cxx-copy-defaults-"));
  const socket = join(directory, "server");
  const daemon = globalThis.process.env.TMUX_CXX_DAEMON;
  if (!daemon) throw new Error("TMUX_CXX_DAEMON is required");
  process = spawn(daemon, ["serve", "--socket", socket, "--ready-fd", "3"], {
    stdio: ["ignore", "pipe", "pipe", "pipe"],
    env: serverEnvironment(),
  });
  await awaitServerReady(process);
  const client = new ServerConnection(socket);
  try {
    const session = await client.createSession("copy-defaults", "/bin/cat");
    await client.setWindowOption(session.window, "mode-keys", "emacs");
    await client.sendPaneInput(session.pane, Buffer.from("row\n".repeat(30) + "done\n"));
    await client.waitPaneOutput(session.pane, Buffer.from("done\r\n"));
    await client.enterCopyMode(session.pane);
    await client.moveCopyCursorTo(session.pane, "history_start");
    await client.moveCopyCursorTo(session.pane, "line_start");
    await client.moveCopyCursor(session.pane, "right", undefined);
    const moved = await client.copyMode(session.pane);
    expect(moved.mode?.cursor).toEqual({ row: 0, column: 1 });
    await client.scrollCopyMode(session.pane, "line_down", undefined);
    const scrolled = await client.copyMode(session.pane);
    expect(scrolled.mode?.viewportTop).toBe(1);
    expect(scrolled.mode?.cursor).toEqual({ row: 1, column: 1 });
    await client.moveCopyCursor(session.pane, "right", 0);
    await client.scrollCopyMode(session.pane, "line_down", 0);
    expect(await client.copyMode(session.pane)).toEqual(scrolled);
    expect(
      /** Reject an invalid cursor count before admitting an operation. */
      () => client.moveCopyCursor(session.pane, "right", Number.NaN),
    ).toThrow(RangeError);
    expect(
      /** Reject an invalid scrolling count before admitting an operation. */
      () => client.scrollCopyMode(session.pane, "line_down", -1),
    ).toThrow(RangeError);
    expect(
      /** Supply an invalid runtime spelling without weakening the public declaration. */
      () => {
        Reflect.apply(client.copySelection.bind(client), undefined, [session.pane, "invalid"]);
      },
    ).toThrow(RangeError);
    expect(await client.copyMode(session.pane)).toEqual(scrolled);
    await client.moveCopyCursorTo(session.pane, "history_start");
    await client.moveCopyCursorTo(session.pane, "line_start");
    await client.beginCopySelection(session.pane);
    await client.moveCopyCursor(session.pane, "right");
    const copied = await client.copySelection(session.pane, undefined);
    if (copied === null) throw new Error("nonempty default copy returned no buffer");
    expect(await client.readPasteBuffer(copied.name)).toEqual(Buffer.from("r"));
    expect((await client.copyMode(session.pane)).mode?.selection).toBeNull();
  } finally {
    client.close();
  }
}
test("Node copy methods treat explicit undefined as omitted", copyDefaults);

/** Read native-only startup causes repeatedly without consuming or sharing their array. */
async function startupConfigurationCauses(): Promise<void> {
  directory = mkdtempSync(join(tmpdir(), "tmux-cxx-startup-"));
  const socket = join(directory, "server");
  const configuration = join(directory, "startup.conf");
  writeFileSync(
    configuration,
    "set-option -g mode-keys invalid\nwait-for -S node-startup-observed\n",
  );
  const daemon = globalThis.process.env.TMUX_CXX_DAEMON;
  if (!daemon) throw new Error("TMUX_CXX_DAEMON is required");
  process = spawn(
    daemon,
    ["serve", "--socket", socket, "--ready-fd", "3", "--config", configuration],
    { stdio: ["ignore", "pipe", "pipe", "pipe"], env: serverEnvironment() },
  );
  await awaitServerReady(process);
  const client = new ServerConnection(socket);
  try {
    await client.waitForSignal("node-startup-observed", 500);
    const snapshot = await client.startupConfiguration();
    expect(snapshot.phase).toBe("complete");
    expect(snapshot.causes).toHaveLength(1);
    expect(snapshot.causes[0]).toContain("mode-keys");
    expect(snapshot.causesTruncated).toBe(false);
    snapshot.causes.length = 0;
    const repeated = await client.startupConfiguration();
    expect(repeated.causes).toHaveLength(1);
    expect(repeated.serverInstance).toBe(snapshot.serverInstance);
    expect(repeated.phase).toBe(snapshot.phase);
  } finally {
    client.close();
  }
}
test("Node startup causes remain readable", startupConfigurationCauses);

/** Preserve typed hook owners, copied bodies, and inherited execution through the real daemon. */
async function hookAssignments(): Promise<void> {
  directory = mkdtempSync(join(tmpdir(), "tmux-cxx-node-hooks-"));
  const socket = join(directory, "server");
  const daemon = globalThis.process.env.TMUX_CXX_DAEMON;
  if (!daemon) throw new Error("TMUX_CXX_DAEMON is required");
  process = spawn(daemon, ["serve", "--socket", socket, "--ready-fd", "3"], {
    stdio: ["ignore", "pipe", "pipe", "pipe"],
    env: serverEnvironment(),
  });
  await awaitServerReady(process);
  const connection = new ServerConnection(socket);
  try {
    const session = await connection.createSession("hooks", "/bin/cat");
    const owner = { kind: "session" as const, session: session.id };
    await connection.setHook(
      { kind: "global_session" },
      "session-renamed",
      "set-buffer -b hook-result 'two words'; wait-for -S node-hook-done",
    );
    expect((await connection.hooks(owner)).owner).toEqual(owner);
    expect((await connection.hooks(owner)).hooks[2]).toMatchObject({ members: null });
    await connection.setHook(owner, "session-renamed", null);
    expect((await connection.hooks(owner)).hooks[2]).toMatchObject({ members: [] });
    await connection.setHook(owner, "session-renamed", "");
    expect(await connection.appendHook(owner, "session-renamed", "")).toBe(1);
    await connection.setHookMember(owner, "session-renamed", 7, "setb -b local 'exact argument'");
    const copied = (await connection.hooks(owner)).hooks[2];
    expect(copied).toMatchObject({
      name: "session-renamed",
      scope: "session",
      members: [
        { index: 0, commands: [] },
        { index: 1, commands: [] },
        {
          index: 7,
          commands: [
            {
              name: "set-buffer",
              arguments: [Buffer.from("-b"), Buffer.from("local"), Buffer.from("exact argument")],
            },
          ],
        },
      ],
    });
    await expect(
      connection.setHook(owner, "session-renamed", "set-buffer x; missing-command"),
    ).rejects.toMatchObject({ code: "invalid_argument" });
    expect((await connection.hooks(owner)).hooks[2]).toEqual(copied);
    expect(await connection.removeHookMember(owner, "session-renamed", 7)).toBe(true);
    expect(await connection.removeHookMember(owner, "session-renamed", 7)).toBe(false);
    expect(await connection.unsetHook(owner, "session-renamed")).toBe(true);
    expect(await connection.unsetHook(owner, "session-renamed")).toBe(false);
    await connection.renameSession(session.id, "hook-fired");
    await connection.waitForSignal("node-hook-done", 500);
    expect(await connection.readPasteBuffer("hook-result")).toEqual(Buffer.from("two words"));
    await connection.setHook(owner, "session-renamed", "kill-session -t missing-hook-target");
    await connection.setHookMember(owner, "session-renamed", 7, "wait-for -S diagnostics-done");
    await connection.renameSession(session.id, "committed");
    await connection.waitForSignal("diagnostics-done", 500);
    expect((await connection.sessions())[0].name).toBe("committed");
    const diagnostics = await connection.hookDiagnostics();
    expect(diagnostics.serverInstance).toBe((await connection.hooks(owner)).serverInstance);
    expect(diagnostics.discarded).toBe(0n);
    expect(diagnostics.records).toHaveLength(1);
    expect(diagnostics.records[0]).toMatchObject({
      hook: "session-renamed",
      scope: "session",
      subject: { kind: "session", id: session.id, name: "committed" },
      target: {
        session: session.id,
        windowLink: session.link,
        window: session.window,
        pane: session.pane,
      },
      error: { name: "TmuxError", code: "not_found", effects: "possible" },
    });
    expect(diagnostics.records[0].error).toBeInstanceOf(Error);
    await connection.renameSession(session.id, "later");
    await connection.waitForSignal("diagnostics-done", 500);
    expect((await connection.hookDiagnostics()).records).toHaveLength(2);
    expect(diagnostics.records).toHaveLength(1);
    const otherOwners = [
      { kind: "global_window" as const },
      { kind: "window" as const, window: session.window },
      { kind: "pane" as const, pane: session.pane },
    ];
    await Promise.all(
      otherOwners.map(
        /** Check each independent owner's identity and reject a session-scoped assignment. */
        async (other) => {
          expect((await connection.hooks(other)).owner).toEqual(other);
          await expect(connection.setHook(other, "session-renamed", "")).rejects.toMatchObject({
            code: "invalid_argument",
          });
        },
      ),
    );
    await connection.killSession(session.id);
    await expect(connection.hooks(owner)).rejects.toMatchObject({ code: "not_found" });
    await connection.closeAsync();
    expect(diagnostics.records[0].subject).toMatchObject({ name: "committed" });
  } finally {
    connection.close();
  }
}
test("Node hook assignments preserve ownership and execution", hookAssignments);

/** Preserve runtime key definitions and copied byte arguments through the native daemon. */
async function keyTableAssignments(): Promise<void> {
  directory = mkdtempSync(join(tmpdir(), "tmux-cxx-node-keys-"));
  const socket = join(directory, "server");
  const daemon = globalThis.process.env.TMUX_CXX_DAEMON;
  if (!daemon) throw new Error("TMUX_CXX_DAEMON is required");
  process = spawn(daemon, ["serve", "--socket", socket, "--ready-fd", "3"], {
    stdio: ["ignore", "pipe", "pipe", "pipe"],
    env: serverEnvironment(),
  });
  await awaitServerReady(process);
  const connection = new ServerConnection(socket);
  try {
    await connection.bindKey("node-keys", "x", "setb -b selected 'two words'", "key note");
    const snapshot = await connection.keyTables();
    const copied = snapshot.tables.find(
      /** Select the table created by this owned native connection. */
      (table) => table.name === "node-keys",
    );
    expect(copied).toEqual({
      name: "node-keys",
      bindings: [
        {
          key: "x",
          note: "key note",
          commands: [
            {
              name: "set-buffer",
              arguments: [Buffer.from("-b"), Buffer.from("selected"), Buffer.from("two words")],
            },
          ],
        },
      ],
    });
    await expect(
      connection.bindKey("node-keys", "x", "set-buffer changed; missing-command"),
    ).rejects.toMatchObject({ code: "invalid_argument" });
    expect(await connection.keyTables()).toEqual(snapshot);
    await connection.bindKey("node-keys", "x", "set-buffer -b selected changed", null);
    await connection.bindKey("node-keys", "y", "set-buffer -b selected second", "");
    const replaced = (await connection.keyTables()).tables.find(
      /** Read the replacement without mutating the retained earlier snapshot. */
      (table) => table.name === "node-keys",
    );
    expect(replaced?.bindings[0].note).toBe(null);
    expect(replaced?.bindings[1].note).toBe("");
    expect(copied?.bindings[0].commands[0].arguments[2]).toEqual(Buffer.from("two words"));
    await expect(connection.selectClientKeyTable(99999n, "node-keys")).rejects.toMatchObject({
      code: "not_found",
    });
    expect(await connection.unbindKey("node-keys", "x")).toBe(true);
    expect(await connection.unbindKey("node-keys", "x")).toBe(false);
    expect(await connection.removeKeyTable("node-keys")).toBe(true);
    expect(await connection.removeKeyTable("node-keys")).toBe(false);
  } finally {
    await connection.closeAsync();
  }
}
test("Node key tables preserve atomic definitions and copied bodies", keyTableAssignments);
