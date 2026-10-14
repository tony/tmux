import { afterEach, expect, test } from "vitest";
import tmux from "tmux-cxx";
import { AsyncLocalStorage } from "node:async_hooks";
import { spawn, type ChildProcess } from "node:child_process";
import { mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

const { ServerConnection } = tmux;
let daemon: ChildProcess | undefined;
let directory: string | undefined;

/** Stop this fixture's daemon and remove its owned socket directory. */
async function disposeDaemon(): Promise<void> {
  if (daemon && daemon.exitCode === null) {
    const exited = new Promise<number | null>(
      /** Observe process exit before sending the shutdown signal. */
      (resolve) => {
        daemon?.once("exit", resolve);
      },
    );
    daemon.kill("SIGTERM");
    expect(await exited).toBe(0);
  }
  if (directory) rmSync(directory, { recursive: true });
  daemon = undefined;
  directory = undefined;
}
afterEach(disposeDaemon);

/** Admit requests only after the owned daemon signals explicit socket readiness. */
function awaitReady(child: ChildProcess): Promise<void> {
  return new Promise(
    /** Subscribe to readiness and startup failures before awaiting the daemon. */
    (resolve, reject) => {
      const ready = child.stdio[3];
      if (!ready) {
        reject(new Error("owned daemon has no readiness pipe"));
        return;
      }
      /** Remove startup listeners once readiness or failure is known. */
      function cleanup(): void {
        child.off("exit", exited);
        child.off("error", failed);
        ready?.off("data", signalled);
      }
      /** Reject a daemon that exits before its readiness signal. */
      function exited(code: number | null): void {
        cleanup();
        reject(new Error(`owned daemon exited before readiness: ${code}`));
      }
      /** Preserve process-start errors without retaining startup listeners. */
      function failed(error: Error): void {
        cleanup();
        reject(error);
      }
      /** Accept only the documented readiness byte from this daemon. */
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

/** Preserve runtime settings while keeping editor defaults and injected preload outside fixture programs. */
function daemonEnvironment(): Record<string, string> {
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
  for (const [name, value] of Object.entries(process.env)) {
    if (value !== undefined && (allowed.has(name) || name.startsWith("TMUX_CXX_"))) {
      environment[name] = value;
    }
  }
  return environment;
}

/** Start one real C++ daemon on a fixture-owned socket with event-driven readiness. */
async function startDaemon(): Promise<string> {
  directory = mkdtempSync(join(tmpdir(), "tmux-cxx-node-requests-"));
  const socket = join(directory, "server");
  const executable = process.env.TMUX_CXX_DAEMON;
  if (!executable) throw new Error("TMUX_CXX_DAEMON is required");
  daemon = spawn(executable, ["serve", "--socket", socket, "--ready-fd", "3"], {
    stdio: ["ignore", "pipe", "pipe", "pipe"],
    env: daemonEnvironment(),
  });
  await awaitReady(daemon);
  return socket;
}

/** Reject an aborted mutation without changing daemon state or closing a sibling connection. */
async function alreadyAbortedRequest(): Promise<void> {
  const socket = await startDaemon();
  const connection = new ServerConnection(socket);
  const sibling = new ServerConnection(socket);
  try {
    const owner = (await connection.windowOptions(null)).serverInstance;
    const signal = AbortSignal.abort("before-admission");
    await expect(
      connection.createSession("must-not-exist", "/bin/cat", { signal }),
    ).rejects.toMatchObject({
      code: "cancelled",
      operation: "session.create",
      serverInstance: owner,
      effects: "none",
    });
    expect(await connection.sessions()).toEqual([]);
    const session = await sibling.createSession("sibling-survives", "/bin/cat");
    expect(
      (await connection.sessions()).map(
        /** Compare actual persistent identities observed after sibling creation. */
        (observed) => observed.id,
      ),
    ).toEqual([session.id]);
  } finally {
    connection.close();
    sibling.close();
  }
}

test("already-aborted requests leave the daemon unchanged", alreadyAbortedRequest);

/** Retain bounded admission through wait delivery and reuse capacity after native retirement. */
async function boundedAdmission(): Promise<void> {
  const socket = await startDaemon();
  const connection = new ServerConnection(socket, {
    maxPending: 1,
    requestWorkers: 1,
    waitWorkers: 1,
  });
  const sibling = new ServerConnection(socket);
  try {
    const session = await connection.createSession("bounded-admission", "/bin/cat");
    const baseline = await connection.observeSessions();
    const waiting = connection.waitSessionEvents(baseline.nextEvent, 500);
    await expect(connection.renameSession(session.id, "rejected")).rejects.toMatchObject({
      code: "backpressure",
      operation: "session.rename",
      serverInstance: baseline.nextEvent.serverInstance,
      effects: "none",
    });
    expect((await sibling.sessions())[0].name).toBe("bounded-admission");
    await sibling.renameSession(session.id, "released-by-sibling");
    expect((await waiting).records[0].event).toMatchObject({
      kind: "session_renamed",
      name: "released-by-sibling",
    });
    await connection.renameSession(session.id, "capacity-reused");
    expect((await sibling.sessions())[0].name).toBe("capacity-reused");
  } finally {
    connection.close();
    sibling.close();
  }
}

test("bounded requests retain admission until delivery", boundedAdmission);

/** Preserve ordinary request progress and async contexts while the observation pool is saturated. */
async function observationCapacity(): Promise<void> {
  const socket = await startDaemon();
  const connection = new ServerConnection(socket, {
    requestWorkers: 1,
    waitWorkers: 1,
    maxPending: 8,
  });
  const context = new AsyncLocalStorage<string>();
  try {
    const session = await connection.createSession("observation-capacity", "/bin/cat");
    const baseline = await connection.observeSessions();
    const first = connection.waitSessionEvents(baseline.nextEvent, 500);
    const second = connection.waitSessionEvents(baseline.nextEvent, 500);
    const third = connection.waitSessionEvents(baseline.nextEvent, 500);

    /** Deliver one real mutation within the request's captured async context. */
    async function mutate(): Promise<string | undefined> {
      await connection.renameSession(session.id, "ordinary-request-progress");
      return context.getStore();
    }

    /** Observe persistent state within a separately captured async context. */
    async function observe(): Promise<string | undefined> {
      expect((await connection.sessions())[0].id).toBe(session.id);
      return context.getStore();
    }

    const contexts = await Promise.all([
      context.run("mutation-context", mutate),
      context.run("observation-context", observe),
    ]);
    expect(contexts).toEqual(["mutation-context", "observation-context"]);
    expect(context.getStore()).toBeUndefined();
    for (const batch of await Promise.all([first, second, third])) {
      expect(batch.records[0].event).toMatchObject({
        kind: "session_renamed",
        name: "ordinary-request-progress",
      });
    }
  } finally {
    connection.close();
  }
}

test("observation saturation preserves request and async-context progress", observationCapacity);

/** Keep named waits off the ordinary lane and release global locks only through explicit unlock. */
async function namedWaitChannels(): Promise<void> {
  const socket = await startDaemon();
  const owner = new ServerConnection(socket);
  const connection = new ServerConnection(socket, { requestWorkers: 1, waitWorkers: 1 });
  try {
    const serverInstance = (await connection.windowOptions(null)).serverInstance;
    const signal = AbortSignal.abort("unadmitted-lock");
    await expect(
      connection.lockWaitChannel("pre-aborted", undefined, { signal }),
    ).rejects.toMatchObject({
      code: "cancelled",
      operation: "wait_channel.lock",
      serverInstance,
      effects: "none",
    });
    await owner.lockWaitChannel("pre-aborted");
    await owner.unlockWaitChannel("pre-aborted");
    await Promise.all(
      [0, 751].map(
        /** Reject invalid native wait bounds before request traffic can have effects. */
        (timeoutMs) =>
          expect(connection.waitForSignal("invalid-timeout", timeoutMs)).rejects.toMatchObject({
            code: "invalid_argument",
            operation: "wait_channel.wait",
            serverInstance,
            effects: "none",
          }),
      ),
    );
    await owner.signalWaitChannel("remembered");
    expect(
      await connection.waitForSignal("remembered", undefined, { timeoutMs: 900 }),
    ).toBeUndefined();
    await owner.lockWaitChannel("shared-lock");
    await owner.closeAsync();
    const blocked = connection.lockWaitChannel("shared-lock");
    const settled = Promise.allSettled([blocked]);
    await connection.signalWaitChannel("async-remembered");
    await connection.unlockWaitChannel("shared-lock");
    await settled;
    await expect(blocked).resolves.toBeUndefined();
    expect(await connection.waitForSignal("async-remembered")).toBeUndefined();
    await connection[Symbol.asyncDispose]();
    const observer = new ServerConnection(socket);
    try {
      await expect(observer.lockWaitChannel("shared-lock", 10)).rejects.toMatchObject({
        code: "timeout",
        operation: "wait_channel.lock",
        serverInstance,
        effects: "possible",
      });
      await observer.unlockWaitChannel("shared-lock");
      await observer.lockWaitChannel("shared-lock");
      await observer.unlockWaitChannel("shared-lock");
    } finally {
      await observer.closeAsync();
    }
  } finally {
    await Promise.all([owner.closeAsync(), connection.closeAsync()]);
  }
}

test("named waits preserve request progress and explicit lock ownership", namedWaitChannels);

/** Drain cancelled native waits before disposal while preserving sibling access to persistent sessions. */
async function cancelledRequestDrain(): Promise<void> {
  const socket = await startDaemon();
  const connection = new ServerConnection(socket);
  const sibling = new ServerConnection(socket);
  try {
    const session = await connection.createSession("cancel-drain", "/bin/cat");
    const baseline = await connection.observeSessions();
    const controller = new AbortController();
    const waiting = connection.waitSessionEvents(baseline.nextEvent, 500, {
      signal: controller.signal,
    });
    const cancelled = waiting.then(
      /** Reject a completed wait after its caller aborts the request. */
      () => {
        throw new Error("aborted observation unexpectedly succeeded");
      },
      /** Preserve native cancellation classification after the held request drains. */
      (error: unknown) => {
        expect(error).toMatchObject({
          code: "cancelled",
          operation: "session.wait_events",
          serverInstance: baseline.nextEvent.serverInstance,
          effects: "none",
        });
      },
    );
    await sibling.sessions();
    controller.abort("cancel-observation");
    await cancelled;
    await connection.renameSession(session.id, "after-cancellation");
    const after = await connection.observeSessions();
    const pending = connection.waitSessionEvents(after.nextEvent, 500);
    let retired = false;
    const interrupted = pending.then(
      /** Reject a successful observation after cancellation by connection disposal. */
      () => {
        throw new Error("disposed observation unexpectedly succeeded");
      },
      /** Verify native cancellation delivery before draining disposal completes. */
      (error: unknown) => {
        expect(error).toMatchObject({
          code: "cancelled",
          operation: "session.wait_events",
          effects: "none",
        });
        retired = true;
      },
    );
    await Promise.all([
      connection.closeAsync(),
      connection.closeAsync(),
      connection[Symbol.asyncDispose](),
    ]);
    expect(retired).toBe(true);
    await interrupted;
    await expect(connection.sessions()).rejects.toMatchObject({
      code: "closed",
      operation: "session.list",
      effects: "none",
    });
    expect((await sibling.sessions())[0]).toMatchObject({
      id: session.id,
      name: "after-cancellation",
    });
  } finally {
    connection.close();
    sibling.close();
  }
}

test("request cancellation and disposal drain without owning sessions", cancelledRequestDrain);

/** Give each observer read a fresh native deadline and drain disposal without closing sibling observers. */
async function observerDisposal(): Promise<void> {
  const socket = await startDaemon();
  const connection = new ServerConnection(socket, { timeoutMs: 200, maxPending: 1 });
  const sibling = new ServerConnection(socket);
  try {
    const session = await connection.createSession("observer-disposal", "/bin/cat");
    const stream = await connection.subscribeSessions();
    const other = await connection.subscribeSessions();
    try {
      const first = stream.next({ timeoutMs: 120 });
      await expect(connection.sessions()).rejects.toMatchObject({
        code: "backpressure",
        operation: "session.list",
        effects: "none",
      });
      expect(await first).toBeNull();
      expect(await stream.next({ timeoutMs: 120 })).toBeNull();
      const pending = stream.next({ timeoutMs: 120 });
      let settled = false;
      const rejected = pending.then(
        /** Reject an item returned after this observer was disposed. */
        () => {
          throw new Error("disposed observer unexpectedly returned an item");
        },
        /** Verify read rejection delivery before asynchronous observer disposal completes. */
        (error: unknown) => {
          if (!(error instanceof Error) || !("code" in error)) {
            throw new Error("disposed observer did not return a classified native error");
          }
          expect(["cancelled", "closed"]).toContain(error.code);
          expect(error).toMatchObject({
            operation: "session.wait_events",
            effects: "none",
          });
          settled = true;
        },
      );
      await stream[Symbol.asyncDispose]();
      expect(settled).toBe(true);
      await rejected;
      const surviving = other.next({ timeoutMs: 120 });
      await sibling.renameSession(session.id, "surviving-observer");
      expect(await surviving).toMatchObject({
        kind: "event",
        event: { kind: "session_renamed", name: "surviving-observer" },
      });
      expect((await connection.sessions())[0].name).toBe("surviving-observer");
    } finally {
      stream.close();
      other.close();
    }
  } finally {
    connection.close();
    sibling.close();
  }
}

test("observer disposal drains reads and preserves sibling observation", observerDisposal);

/** Retire a cancelled queued observer without waiting for another observer's active native wait. */
async function queuedObserverCancellation(): Promise<void> {
  const socket = await startDaemon();
  const connection = new ServerConnection(socket, { waitWorkers: 1, maxPending: 4 });
  const sibling = new ServerConnection(socket);
  let occupied: Promise<void> | undefined;
  try {
    await connection.createSession("queued-observer-cancel", "/bin/cat");
    const stream = await connection.subscribeSessions();
    let firstRetired = false;
    occupied = connection.waitSessionEvents(stream.initial.nextEvent, 750).then(
      /** Record ordinary expiry so queued observer cancellation cannot credit an already-freed lane. */
      (batch) => {
        firstRetired = true;
        expect(batch.records).toEqual([]);
      },
      /** Record retirement when fixture closure cancels the intentionally held observation. */
      (_error: unknown) => {
        firstRetired = true;
      },
    );
    const controller = new AbortController();
    const read = stream.next({ signal: controller.signal }).then(
      /** Reject successful delivery after this queued observer's caller aborted its read. */
      () => {
        throw new Error("aborted queued observer unexpectedly succeeded");
      },
      /** Retain the stream facade's documented caller-abort classification. */
      (error: unknown) => expect(error).toMatchObject({ name: "AbortError" }),
    );
    controller.abort();
    await read;
    expect(firstRetired).toBe(false);
    await stream[Symbol.asyncDispose]();
    expect((await sibling.sessions())[0].name).toBe("queued-observer-cancel");
  } finally {
    await connection.closeAsync();
    sibling.close();
    await occupied;
  }
}

test("queued observer cancellation retires before an active wait", queuedObserverCancellation);
