import assert from "node:assert/strict";
import tmux from "tmux-cxx";

/** Observe Python's mutation, rename the same session, and preserve it after disposal. */
async function inspectSharedServer() {
  const socket = process.argv[2];
  if (!socket) throw new Error("an owned socket is required");
  const connection = new tmux.ServerConnection(socket, {
    requestWorkers: 1,
    waitWorkers: 1,
  });
  const request = { timeoutMs: 900, signal: new AbortController().signal };
  /** @type {bigint} */
  let sessionId;
  try {
    const sessions = await connection.sessions(request);
    if (sessions.length !== 1 || sessions[0].name !== "python") {
      throw new Error("Node did not observe Python's session mutation");
    }
    sessionId = sessions[0].id;
    await assert.rejects(
      connection.createSession("must-not-exist", undefined, {
        signal: AbortSignal.abort("before-admission"),
      }),
      { name: "TmuxError", code: "cancelled", effects: "none" },
    );
    assert.deepEqual(await connection.sessions(request), sessions);
    await connection.renameSession(sessionId, "node", request);
    const attached = (await connection.clients(request)).find(
      /** Select the terminal owned by the shared Python integration fixture. */
      (client) => client.session === sessionId && client.hasTerminal,
    );
    assert(attached, "shared terminal attachment is missing");
    await connection.bindKey(
      "node-selected",
      "n",
      "set-buffer -b node-selected node; wait-for -S node-selection-done",
      undefined,
      request,
    );
    await connection.selectClientKeyTable(attached.id, "node-selected", request);
  } finally {
    await connection.closeAsync();
    await connection[Symbol.asyncDispose]();
  }
  const observer = new tmux.ServerConnection(socket);
  try {
    const retained = await observer.sessions();
    assert.equal(retained.length, 1);
    assert.equal(retained[0].id, sessionId);
    assert.equal(retained[0].name, "node");
  } finally {
    await observer[Symbol.asyncDispose]();
  }
}

await inspectSharedServer();
