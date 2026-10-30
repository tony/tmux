import assert from "node:assert/strict";
import { readFileSync, realpathSync } from "node:fs";
import { createRequire } from "node:module";
import { dirname, isAbsolute, relative, resolve } from "node:path";
import tmux from "tmux-cxx";

/** Verify installed addon ownership before mutating the Python-created persistent session. */
async function exerciseInstalledServer(): Promise<void> {
  const [socket, record, consumer, expectedName, outputToken] = process.argv.slice(2);
  assert(
    socket && record && consumer && expectedName && outputToken,
    "consumer arguments required",
  );
  const require = createRequire(import.meta.url);
  const entry = realpathSync(require.resolve("tmux-cxx"));
  const root = realpathSync(resolve(consumer, "node_modules/tmux-cxx"));
  assert.equal(dirname(entry), root, "Node loaded a facade outside the installed package");
  const addon = realpathSync(
    require.resolve("tmux-cxx").replace(/index\.cjs$/, "dist/tmux_cxx.node"),
  );
  const within = relative(root, addon);
  assert(!isAbsolute(within) && !within.startsWith(".."), "addon is outside the installed package");
  assert(require.cache[addon], "installed addon was not loaded");
  const [sessionText, paneText, owner] = readFileSync(record, "utf8").trim().split(" ");
  assert(sessionText && paneText && owner, "invalid shared session record");
  const session = BigInt(sessionText);
  const pane = BigInt(paneText);
  const connection = new tmux.ServerConnection(socket, {
    timeoutMs: 900,
    maxPending: 16,
    requestWorkers: 1,
    waitWorkers: 1,
  });
  const request = { timeoutMs: 900, signal: new AbortController().signal };
  try {
    const observation = await connection.observeSessions(request);
    assert.equal(observation.nextEvent.serverInstance, owner);
    assert.equal(observation.sessions.length, 1);
    assert.equal(observation.sessions[0].id, session);
    assert.equal(observation.sessions[0].pane, pane);
    assert.equal(observation.sessions[0].name, expectedName);
    const hookOwner = { kind: "session" as const, session };
    const hookTable = await connection.hooks(hookOwner);
    assert.equal(hookTable.serverInstance, owner);
    assert.deepEqual(hookTable.owner, hookOwner);
    const assignedHook = hookTable.hooks[2];
    assert.equal(assignedHook.name, "session-renamed");
    assert(assignedHook.members !== null);
    assert.equal(assignedHook.members[0].commands[0].name, "kill-session");
    assert(Buffer.isBuffer(assignedHook.members[0].commands[0].arguments[0]));
    const hookSignal = `installed-node-hook-${process.pid}`;
    const previousDiagnostics = await connection.hookDiagnostics();
    assert.equal(previousDiagnostics.serverInstance, owner);
    assert.equal(previousDiagnostics.discarded, 0n);
    assert(previousDiagnostics.records.length > 0);
    assert.equal(previousDiagnostics.records[0].error.code, "not_found");
    await connection.setHook(
      hookOwner,
      "session-renamed",
      "kill-session -t missing-installed-hook-target",
    );
    await connection.setHookMember(hookOwner, "session-renamed", 7, `wait-for -S ${hookSignal}`);
    const keyTables = await connection.keyTables();
    assert.equal(keyTables.serverInstance, owner);
    const keyTable = keyTables.tables.find(
      /** Read the runtime definition persisted by the installed Python consumer. */
      (table) => table.name === "installed-keys",
    );
    assert(keyTable);
    assert.equal(keyTable.bindings[0].note, outputToken === "node-current-pty" ? "python" : "node");
    assert.deepEqual(
      keyTable.bindings[0].commands[0].arguments.at(-1),
      Buffer.from("installed bytes"),
    );
    await connection.bindKey(
      "installed-keys",
      "a",
      "set-buffer -b key-result 'installed bytes'",
      "node",
    );
    await connection.bindKey("installed-temporary-keys", "b", "set-buffer temporary");
    await connection.bindKey("installed-temporary-keys", "c", "set-buffer retained");
    assert.equal(await connection.unbindKey("installed-temporary-keys", "b"), true);
    assert.equal(await connection.removeKeyTable("installed-temporary-keys"), true);
    await assert.rejects(
      connection.createSession("must-not-exist", undefined, {
        signal: AbortSignal.abort("before-admission"),
      }),
      {
        name: "TmuxError",
        code: "cancelled",
        operation: "session.create",
        serverInstance: owner,
        effects: "none",
      },
    );
    assert.deepEqual(await connection.observeSessions(request), observation);
    const selection = await connection.sessionWindowSelection(session, request);
    assert.equal(selection.serverInstance, owner);
    assert.equal(selection.session, session);
    assert.equal(typeof selection.session, "bigint");
    assert.equal(selection.currentLink, observation.sessions[0].link);
    assert.equal(typeof selection.currentLink, "bigint");
    assert.equal(selection.previousLink, null);
    assert.equal(typeof selection.revision, "bigint");
    const window = observation.sessions[0].window;
    const layout = await connection.windowLayout(window, request);
    assert.equal(layout.serverInstance, owner);
    assert.equal(layout.window, window);
    assert(layout.layout.length > 0);
    assert.equal(layout.visibleLayout, layout.layout);
    const status = await connection.paneStatus(pane, request);
    assert.equal(status.serverInstance, owner);
    assert.equal(status.pane, pane);
    assert(status.historySize <= status.historyLimit);
    assert.equal(typeof status.historyBytes, "bigint");
    assert(status.historyBytes >= 0n);
    assert.equal(status.dead, false);
    await assert.rejects(connection.paneStatus(99999n, request), {
      name: "TmuxError",
      code: "not_found",
      operation: "pane.status",
      serverInstance: owner,
      effects: "none",
    });
    const firstRuntime = outputToken === "node-current-pty";
    const previousCopy = await connection.copyMode(pane);
    assert.equal(previousCopy.serverInstance, owner);
    assert.equal(previousCopy.pane, pane);
    assert(previousCopy.mode && previousCopy.mode.selection, "installed copy state was lost");
    assert(previousCopy.mode.source.kind === "program_history");
    assert.equal(previousCopy.mode.selection.end.column, 2);
    const defaults = await connection.windowOptions(null);
    assert.equal(defaults.window, null);
    assert.equal(defaults.serverInstance, owner);
    assert.equal(defaults.modeKeys, firstRuntime ? "vi" : "emacs");
    const previousOptions = await connection.windowOptions(window);
    assert.equal(previousOptions.window, window);
    assert.equal(previousOptions.serverInstance, owner);
    assert.equal(previousOptions.modeKeys, firstRuntime ? "emacs" : "vi");
    await connection.setWindowOption(null, "mode-keys", firstRuntime ? "emacs" : "vi");
    await connection.setWindowOption(window, "mode-keys", firstRuntime ? "vi" : "emacs");
    const options = await connection.windowOptions(window);
    assert.equal(options.modeKeys, firstRuntime ? "vi" : "emacs");
    assert.equal(typeof options.revision, "bigint");
    assert(options.revision > previousOptions.revision);
    const previousPanes = await connection.panes(window);
    assert.equal(previousPanes.length, 3);
    const singleton = await connection.createSession("installed-zoom", "/bin/cat");
    const singleZoom = await connection.togglePaneZoom(singleton.pane);
    assert.equal(singleZoom.serverInstance, owner);
    assert.equal(singleZoom.pane, null);
    const zoomedSplit = await connection.splitPane(
      singleton.pane,
      "left_right",
      undefined,
      true,
      request,
    );
    assert.equal((await connection.windowZoom(singleton.window)).pane, zoomedSplit.id);
    assert.deepEqual([zoomedSplit.rows, zoomedSplit.columns], [24, 80]);
    await connection.selectPane(singleton.pane);
    assert.equal((await connection.windowZoom(singleton.window)).pane, null);
    await connection.killSession(singleton.id);
    const zoomed = await connection.togglePaneZoom(pane);
    assert.equal(zoomed.serverInstance, owner);
    assert.equal(zoomed.window, window);
    assert.equal(zoomed.pane, pane);
    assert.equal(typeof zoomed.revision, "bigint");
    await connection.selectPane(previousPanes[1].id, true);
    assert.equal((await connection.windowZoom(window)).pane, previousPanes[1].id);
    await connection.selectPane(pane, false);
    assert.equal((await connection.windowZoom(window)).pane, null);
    assert.deepEqual(
      (await connection.panes(window)).map(
        /** Verify installed zoom restores the original shared partition. */
        (value) => [value.top, value.left, value.rows, value.columns],
      ),
      previousPanes.map(
        /** Retain the original rectangles before installed zoom mutations. */
        (value) => [value.top, value.left, value.rows, value.columns],
      ),
    );
    const resized = await connection.resizePaneTo(previousPanes[1].id, 30, undefined, request);
    assert.equal(resized.window, window);
    assert.equal(resized.columns, 30);
    assert.equal(resized.active, false);
    const advanced = await connection.nextLayout(window);
    const restored = await connection.previousLayout(window);
    assert.equal(advanced.id, window);
    assert.equal(restored.id, window);
    assert.equal(advanced.pane, pane);
    assert.equal(restored.pane, pane);
    assert.equal(typeof restored.revision, "bigint");
    assert(restored.revision > advanced.revision);
    const preset = firstRuntime ? "even-horizontal" : "tiled";
    const arranged = await connection.selectLayout(window, preset);
    assert.equal(arranged.pane, pane);
    const arrangedPanes = await connection.panes(window);
    assert.deepEqual(
      arrangedPanes.map(
        /** Retain logical identities while applying an installed layout operation. */
        (value) => value.id,
      ),
      previousPanes.map(
        /** Copy the three persistent pane identities before rearrangement. */
        (value) => value.id,
      ),
    );
    assert.deepEqual(
      arrangedPanes.map(
        /** Preserve the original active pane across both installed Node runtimes. */
        (value) => value.active,
      ),
      [true, false, false],
    );
    assert.deepEqual(
      arrangedPanes.map(
        /** Compare pane rectangles from the arranged layout snapshot. */
        (value) => [value.top, value.left, value.rows, value.columns],
      ),
      preset === "even-horizontal"
        ? [
            [0, 0, 24, 26],
            [0, 27, 24, 26],
            [0, 54, 24, 26],
          ]
        : [
            [0, 0, 11, 39],
            [0, 40, 11, 40],
            [12, 0, 12, 80],
          ],
    );
    const arrangedCopy = await connection.copyMode(pane);
    assert(arrangedCopy.mode, "layout resize removed the shared copy mode");
    assert(arrangedCopy.mode.source.kind === "program_history");
    assert.equal(arrangedCopy.mode.source.revision, previousCopy.mode.source.revision);
    assert.equal(arrangedCopy.mode.selection, null);
    assert.equal(arrangedCopy.mode.modeKeys, firstRuntime ? "vi" : "emacs");
    assert.equal(arrangedCopy.mode.highlightKeys, "emacs");
    assert.equal(arrangedCopy.mode.rows, arrangedPanes[0].rows);
    assert.equal(arrangedCopy.mode.columns, arrangedPanes[0].columns);
    assert(arrangedCopy.mode.lines[0].startsWith("installed-copy-seed"));
    await connection.enterCopyMode(pane);
    assert.equal((await connection.copyMode(pane)).displayRevision, arrangedCopy.displayRevision);
    await connection.moveCopyCursorTo(pane, "history_start");
    await connection.moveCopyCursorTo(pane, "line_start");
    await connection.beginCopySelection(pane);
    await connection.moveCopyCursor(pane, "right", 2);
    const copied = await connection.copySelection(pane, "keep_selection");
    assert(copied && copied.automatic, "installed copy returned no automatic buffer");
    assert.deepEqual(
      await connection.readPasteBuffer(copied.name),
      Buffer.from(firstRuntime ? "ins" : "in"),
    );
    await connection.renameSession(session, `installed-hook-probe-${process.pid}`);
    await connection.waitForSignal(hookSignal, 500);
    const diagnostics = await connection.hookDiagnostics();
    const failure = diagnostics.records.at(-1);
    assert(failure && failure.subject.kind === "session");
    assert.equal(failure.subject.id, session);
    assert.equal(failure.subject.name, `installed-hook-probe-${process.pid}`);
    assert.equal(failure.error.code, "not_found");
    assert(diagnostics.records.length > previousDiagnostics.records.length);
    await connection.renameSession(session, "installed-node");
    const buffers = await connection.pasteBuffers();
    assert(
      buffers.some(
        /** Observe the automatic buffer created by the independently installed Python product. */
        (buffer) => buffer.automatic && buffer.name === "buffer0",
      ),
    );
    const automaticBytes = Buffer.from(`printf 'installed-buffer-%s\\n' '${outputToken}'\n`);
    const automatic = await connection.addPasteBuffer(automaticBytes);
    assert(automatic && automatic.automatic);
    assert.equal(automatic.byteCount, automaticBytes.length);
    assert.equal(typeof automatic.revision, "bigint");
    assert.deepEqual(await connection.readPasteBuffer(automatic.name), automaticBytes);
    await connection.pasteTopBuffer(pane);
    assert(
      (
        await connection.waitPaneOutput(
          pane,
          Buffer.from(`installed-buffer-${outputToken}`),
          undefined,
          request,
        )
      ).includes(Buffer.from(`installed-buffer-${outputToken}`)),
    );
    const output = Buffer.from(`installed-${outputToken}`);
    await connection.sendPaneInput(
      pane,
      Buffer.from(`printf 'installed-%s\\n' '${outputToken}'\n`),
    );
    assert((await connection.waitPaneOutput(pane, output, 500)).includes(output));
    await assert.rejects(connection.renameSession(99999n, "missing"), {
      name: "TmuxError",
      code: "not_found",
      operation: "session.rename",
      serverInstance: owner,
      effects: "possible",
    });
  } finally {
    await connection.closeAsync();
    await connection[Symbol.asyncDispose]();
  }
  await assert.rejects(connection.sessions(), {
    name: "TmuxError",
    code: "closed",
    effects: "none",
  });
  const observer = new tmux.ServerConnection(socket);
  try {
    const retained = await observer.observeSessions();
    assert.equal(retained.nextEvent.serverInstance, owner);
    assert.equal(retained.sessions.length, 1);
    assert.equal(retained.sessions[0].id, session);
    assert.equal(retained.sessions[0].pane, pane);
    assert.equal(retained.sessions[0].name, "installed-node");
  } finally {
    await observer[Symbol.asyncDispose]();
  }
}

await exerciseInstalledServer();
