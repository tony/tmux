import { afterEach, expect, test } from "vitest";
import tmux from "tmux-cxx";
import { spawn, type ChildProcess } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { createConnection, createServer, type Server, type Socket } from "node:net";
import { tmpdir } from "node:os";
import { dirname, join, resolve as resolvePath } from "node:path";

const { ServerConnection } = tmux;
const owner = "2".repeat(32);

/** One complete native frame received on its fixture-owned socket. */
interface NativeFrame {
  /** Stable native operation identity. */
  operation: number;
  /** Exact request arguments after the frame header. */
  payload: Buffer;
  /** Socket retained while this request's response is withheld. */
  socket: Socket;
}

/** An isolated native listener and the traffic accepted by its frame handler. */
interface NativePeer {
  /** Public connection endpoint before the native socket suffix. */
  endpoint: string;
  /** Complete request frames in arrival order. */
  traffic: NativeFrame[];
}

const listeners: Server[] = [];
const sockets = new Set<Socket>();
const directories: string[] = [];
const failures: unknown[] = [];
const children: ChildProcess[] = [];

/** Close only this suite's sockets and listeners before removing their endpoint directories. */
async function disposePeers(): Promise<void> {
  const exiting: Promise<number | null>[] = [];
  for (const child of children.splice(0)) {
    if (child.exitCode === null && child.signalCode === null) {
      exiting.push(childExit(child));
      child.kill("SIGKILL");
    }
  }
  await Promise.all(exiting);
  for (const socket of sockets) socket.destroy();
  sockets.clear();
  const closing: Promise<void>[] = [];
  for (const listener of listeners.splice(0)) {
    closing.push(
      new Promise<void>(
        /** Await listener retirement after all owned sockets are closed. */
        (resolve) =>
          listener.close(
            /** Complete cleanup without retaining a native listener handle. */
            () => resolve(),
          ),
      ),
    );
  }
  await Promise.all(closing);
  for (const directory of directories.splice(0)) rmSync(directory, { recursive: true });
  expect(failures.splice(0)).toEqual([]);
}
afterEach(disposePeers);

/** Encode a native counted UTF-8 string without changing its wire representation. */
function nativeString(value: string): Buffer {
  const bytes = Buffer.from(value);
  const length = Buffer.alloc(4);
  length.writeUInt32LE(bytes.length);
  return Buffer.concat([length, bytes]);
}

/** Advertise exact query, rename, and event-wait descriptions for the controlled peer. */
function sessionCatalog(): Buffer {
  const descriptions = [
    { operation: 2, name: "session.list", effect: 0, capability: 1n },
    { operation: 3, name: "session.rename", effect: 1, capability: 2n },
    { operation: 27, name: "session.wait_events", effect: 0, capability: 2048n },
  ];
  const header = Buffer.alloc(18);
  header.writeUInt16LE(2);
  header.writeUInt32LE(1048576, 2);
  header.writeBigUInt64LE(2051n, 6);
  header.writeUInt32LE(descriptions.length, 14);
  const bytes: Buffer[] = [header];
  for (const description of descriptions) {
    const identity = Buffer.alloc(2);
    identity.writeUInt16LE(description.operation);
    const attributes = Buffer.alloc(10);
    attributes.writeUInt16LE(description.effect);
    attributes.writeBigUInt64LE(description.capability, 2);
    bytes.push(identity, nativeString(description.name), attributes);
  }
  return Buffer.concat(bytes);
}

/** Encode one bounded version-two native packet for a request or response. */
function nativePacket(operation: number, payload: Buffer): Buffer {
  const header = Buffer.alloc(12);
  header.write("TMXD");
  header.writeUInt16LE(2, 4);
  header.writeUInt16LE(operation, 6);
  header.writeUInt32LE(payload.length, 8);
  return Buffer.concat([header, payload]);
}

/** Return a successful owner-qualified reply using the established version-two envelope. */
function sendReply(frame: NativeFrame, result: Buffer): void {
  const envelope = Buffer.concat([nativeString(owner), Buffer.alloc(6), result]);
  frame.socket.end(nativePacket(frame.operation, envelope));
}

/** Read one complete native packet through push-driven socket events. */
function readFrame(socket: Socket): Promise<NativeFrame> {
  return new Promise(
    /** Retain fragments until one bounded header and payload have arrived. */
    (resolve, reject) => {
      let bytes = Buffer.alloc(0);
      /** Remove parser subscriptions after completion or a terminal socket failure. */
      function cleanup(): void {
        socket.off("data", received);
        socket.off("error", failed);
        socket.off("end", ended);
      }
      /** Preserve a native socket failure while detaching parser state. */
      function failed(error: Error): void {
        cleanup();
        reject(error);
      }
      /** Reject premature EOF before a complete native packet exists. */
      function ended(): void {
        cleanup();
        reject(new Error("native peer received a truncated frame"));
      }
      /** Validate framing before publishing the complete operation and its exact arguments. */
      function received(fragment: Buffer): void {
        try {
          bytes = Buffer.concat([bytes, fragment]);
          if (bytes.length < 12) return;
          expect(bytes.subarray(0, 4).toString()).toBe("TMXD");
          expect(bytes.readUInt16LE(4)).toBe(2);
          const length = bytes.readUInt32LE(8);
          expect(length).toBeLessThanOrEqual(1048576);
          if (bytes.length < 12 + length) return;
          expect(bytes.length).toBe(12 + length);
          cleanup();
          resolve({ operation: bytes.readUInt16LE(6), payload: bytes.subarray(12), socket });
        } catch (error) {
          cleanup();
          reject(error);
        }
      }
      socket.on("data", received);
      socket.once("error", failed);
      socket.once("end", ended);
    },
  );
}

/** Listen on an owned native endpoint and expose only complete validated request frames. */
async function startPeer(
  handle: (frame: NativeFrame) => void | Promise<void>,
): Promise<NativePeer> {
  const directory = mkdtempSync(join(tmpdir(), "tmux-node-frame-"));
  directories.push(directory);
  const endpoint = join(directory, "sock");
  const traffic: NativeFrame[] = [];
  const listener = createServer(
    /** Parse and retain each accepted request independently of JavaScript client workers. */
    (socket) => {
      sockets.add(socket);
      socket.once(
        "close",
        /** Remove this socket from the fixture's owned cleanup set after closure. */
        () => sockets.delete(socket),
      );
      socket.on(
        "error",
        /** Record unexpected transport errors without leaving an unhandled socket event. */
        (error: Error) => failures.push(error),
      );
      void readFrame(socket)
        .then(
          /** Preserve arrival order before invoking the domain-specific peer response. */
          (frame) => {
            traffic.push(frame);
            return handle(frame);
          },
        )
        .catch(
          /** Retain parser or responder failures for the fixture's cleanup assertion. */
          (error: unknown) => {
            failures.push(error);
            socket.destroy();
          },
        );
    },
  );
  listeners.push(listener);
  await new Promise<void>(
    /** Subscribe to listener startup errors before admitting its endpoint. */
    (resolve, reject) => {
      listener.once("error", reject);
      listener.listen(
        endpoint + ".native",
        /** Publish readiness only after the native listener has bound its owned socket. */
        () => resolve(),
      );
    },
  );
  return { endpoint, traffic };
}

/** Cancel a queued request before its held predecessor retires, without sending its native frame. */
async function queuedCancellation(): Promise<void> {
  let signalHeld: ((frame: NativeFrame) => void) | undefined;
  const held = new Promise<NativeFrame>(
    /** Install the full-frame barrier before the client can enqueue its occupying request. */
    (resolve) => {
      signalHeld = resolve;
    },
  );
  let queries = 0;
  const peer = await startPeer(
    /** Answer negotiation and the warm query, then retain the occupying query's full frame. */
    (frame) => {
      if (frame.operation === 0) {
        if (!frame.payload.equals(Buffer.concat([nativeString(""), Buffer.from([2, 0])]))) {
          throw new Error("invalid native handshake request");
        }
        sendReply(frame, sessionCatalog());
      } else {
        if (frame.operation !== 2 || !frame.payload.equals(nativeString(owner))) {
          throw new Error("invalid owner-qualified session query");
        }
        queries += 1;
        if (queries === 1) sendReply(frame, Buffer.alloc(4));
        else if (queries === 2) signalHeld?.(frame);
        else throw new Error("cancelled queued query sent a native frame");
      }
    },
  );
  const connection = new ServerConnection(peer.endpoint, { requestWorkers: 1, timeoutMs: 250 });
  let occupying: Promise<void> | undefined;
  let frame: NativeFrame | undefined;
  try {
    expect(await connection.sessions()).toEqual([]);
    let firstRetired = false;
    occupying = connection.sessions().then(
      /** Record successful retirement only after the withheld query reply is delivered. */
      (sessions) => {
        firstRetired = true;
        expect(sessions).toEqual([]);
      },
      /** Record deadline retirement so delayed queued cancellation fails the ordering assertion. */
      (error: unknown) => {
        firstRetired = true;
        expect(error).toMatchObject({ code: "timeout", operation: "session.list" });
      },
    );
    frame = await receivedBeforeRetirement(held, occupying);
    const controller = new AbortController();
    const cancelled = connection.sessions({ signal: controller.signal }).then(
      /** Reject a queued query that succeeds after its caller aborted admission. */
      () => {
        throw new Error("cancelled queued query unexpectedly succeeded");
      },
      /** Verify effect-free cancellation after the queued callback is retired. */
      (error: unknown) => {
        expect(error).toMatchObject({
          code: "cancelled",
          operation: "session.list",
          serverInstance: owner,
          effects: "none",
        });
      },
    );
    controller.abort("cancel-queued-query");
    await cancelled;
    expect(firstRetired).toBe(false);
    expect(frame.socket.destroyed).toBe(false);
    expect(queries).toBe(2);
    sendReply(frame, Buffer.alloc(4));
    await occupying;
  } finally {
    if (frame && !frame.socket.destroyed && !frame.socket.writableEnded) {
      sendReply(frame, Buffer.alloc(4));
    }
    await connection.closeAsync();
    await occupying;
  }
}

test("queued cancellation retires before an active predecessor", queuedCancellation);

/** Observe owned child completion after its diagnostic pipes have drained. */
function childExit(child: ChildProcess): Promise<number | null> {
  const diagnosticsDrained =
    child.stdout?.readableEnded !== false && child.stderr?.readableEnded !== false;
  if (child.exitCode !== null && diagnosticsDrained) return Promise.resolve(child.exitCode);
  if (child.signalCode !== null && diagnosticsDrained) return Promise.resolve(null);
  return new Promise(
    /** Subscribe to complete stdio closure and spawn failure before awaiting the child process. */
    (resolve, reject) => {
      child.once("close", resolve);
      child.once("error", reject);
    },
  );
}

/** Require zero child exit and allow only the documented external OpenSSL suppression statistics. */
function expectCleanChild(code: number | null, stderr: string, child: "worker" | "gc"): void {
  const externalStatistics = [
    "-----------------------------------------------------",
    "Suppressions used:",
    "  count      bytes template",
    "      1         24 ossl_load_builtin_compressions",
    "-----------------------------------------------------",
  ].join("\n");
  const diagnostics = stderr.trim();
  const knownStderr = diagnostics === "" || diagnostics === externalStatistics;
  if (code !== 0 || !knownStderr) {
    const directory = resolvePath(dirname(require.resolve("../index.cjs")), "..", "..", "_build");
    writeFileSync(join(directory, `node-${child}-child-${process.version}.stderr.log`), stderr);
    throw new Error(`owned ${child} child exited ${code} with stderr:\n${stderr}`);
  }
}

/** Write one executable fixture script inside its owned temporary directory. */
function ownedScript(name: "worker" | "worker-host" | "gc-host", source: string): string {
  const directory = mkdtempSync(join(tmpdir(), "tmux-node-script-"));
  directories.push(directory);
  const path = join(directory, `${name}.cjs`);
  writeFileSync(path, source);
  return path;
}

/** Observe one expected IPC result while rejecting child failure or the subsecond lifecycle watchdog. */
function childResult(child: ChildProcess, kind: string, signal: AbortSignal): Promise<unknown> {
  return new Promise(
    /** Retain IPC, exit, and deadline subscriptions until one terminal result occurs. */
    (resolve, reject) => {
      /** Remove this result's subscriptions without affecting fixture process ownership. */
      function cleanup(): void {
        child.off("message", received);
        child.off("exit", exited);
        child.off("error", failed);
        signal.removeEventListener("abort", expired);
      }
      /** Accept only the expected child phase and preserve explicit child-side failures. */
      function received(message: unknown): void {
        if (typeof message !== "object" || message === null || !("kind" in message)) return;
        if (message.kind === kind) {
          cleanup();
          resolve(message);
        } else if (message.kind === "failed") {
          cleanup();
          reject(new Error(JSON.stringify(message)));
        }
      }
      /** Reject child exit before its expected lifecycle result is published. */
      function exited(code: number | null): void {
        cleanup();
        reject(new Error(`owned request child exited before ${kind}: ${code}`));
      }
      /** Preserve process errors while releasing this phase's subscriptions. */
      function failed(error: Error): void {
        cleanup();
        reject(error);
      }
      /** Reject a retained request environment instead of leaving the owned child indefinitely alive. */
      function expired(): void {
        cleanup();
        reject(new Error(`owned request child did not complete ${kind}`));
      }
      child.on("message", received);
      child.once("exit", exited);
      child.once("error", failed);
      signal.addEventListener("abort", expired, { once: true });
      if (signal.aborted) expired();
    },
  );
}

/** Observe native socket retirement after a cancelled or terminated request closes its transport. */
function socketClosed(socket: Socket, signal?: AbortSignal): Promise<void> {
  if (socket.closed) return Promise.resolve();
  return new Promise(
    /** Retain the close event while this exact owned native socket is still active. */
    (resolve, reject) => {
      /** Publish transport retirement and detach its lifecycle watchdog. */
      function closed(): void {
        signal?.removeEventListener("abort", expired);
        resolve();
      }
      /** Reject a native socket retained beyond its owned environment's cleanup budget. */
      function expired(): void {
        socket.off("close", closed);
        reject(new Error("terminated environment retained its native request socket"));
      }
      socket.once("close", closed);
      signal?.addEventListener("abort", expired, { once: true });
      if (signal?.aborted) expired();
    },
  );
}

/** Terminate an active native request environment while a sibling remains usable with one libuv worker. */
async function workerTermination(): Promise<void> {
  let signalWait: ((frame: NativeFrame) => void) | undefined;
  const waiting = new Promise<NativeFrame>(
    /** Install the complete-wait barrier before the child environment can load the addon. */
    (resolve) => {
      signalWait = resolve;
    },
  );
  const peer = await startPeer(
    /** Complete catalog and sibling queries while retaining the worker's actual wait request. */
    (frame) => {
      if (frame.operation === 0) {
        if (!frame.payload.equals(Buffer.concat([nativeString(""), Buffer.from([2, 0])]))) {
          throw new Error("invalid worker native handshake request");
        }
        sendReply(frame, sessionCatalog());
      } else if (frame.operation === 2) {
        if (!frame.payload.equals(nativeString(owner))) {
          throw new Error("invalid sibling query owner");
        }
        sendReply(frame, Buffer.alloc(4));
      } else {
        if (frame.operation !== 27) throw new Error("unexpected worker native operation");
        const cursor = Buffer.alloc(12);
        cursor.writeBigUInt64LE(1n);
        cursor.writeUInt32LE(500, 8);
        if (
          !frame.payload.equals(Buffer.concat([nativeString(owner), nativeString(owner), cursor]))
        ) {
          throw new Error("invalid owner-qualified worker wait request");
        }
        signalWait?.(frame);
      }
    },
  );
  const workerScript = String.raw`
const { workerData, parentPort } = require('node:worker_threads');
const tmux = require(workerData.module);
const connection = new tmux.ServerConnection(workerData.endpoint);
/** Report a wait that unexpectedly completes before environment termination. */
function unexpected(value) { parentPort.postMessage({ kind: 'unexpected', value }); }
connection.waitSessionEvents(
  { serverInstance: workerData.owner, nextSequence: 1n }, 500
).then(unexpected, unexpected);
`;
  const script = String.raw`
const assert = require('node:assert/strict');
const { Worker } = require('node:worker_threads');
const config = JSON.parse(process.argv[2]);
const tmux = require(config.module);
/** Drain the worker environment and prove the surviving native sibling still delivers. */
async function main() {
  assert.equal(process.env.UV_THREADPOOL_SIZE, '1');
  const sibling = new tmux.ServerConnection(config.endpoint);
  assert.deepEqual(await sibling.sessions(), []);
  const worker = new Worker(config.workerScript, { workerData: config });
  worker.once('error', failed);
  worker.once('message', failed);
  await new Promise(
    /** Wait for the parent's complete-frame barrier before requesting termination. */
    function awaitTermination(resolve) { process.once('message', resolve); }
  );
  const code = await worker.terminate();
  assert.deepEqual(await sibling.sessions(), []);
  await sibling.closeAsync();
  process.send({ kind: 'terminated', code });
  await new Promise(
    /** Keep the host alive until the parent independently verifies native socket retirement. */
    function awaitSocketRetirement(resolve) { process.once('message', resolve); }
  );
  process.disconnect();
}
/** Preserve child failures for the parent without silently leaving a native worker alive. */
function failed(error) {
  process.send({ kind: 'failed', error: String(error) });
  process.exitCode = 1;
}
main().catch(failed);
`;
  const child = spawn(
    process.execPath,
    [
      ownedScript("worker-host", script),
      JSON.stringify({
        module: require.resolve("../index.cjs"),
        endpoint: peer.endpoint,
        owner,
        workerScript: ownedScript("worker", workerScript),
      }),
    ],
    {
      env: { ...process.env, UV_THREADPOOL_SIZE: "1" },
      stdio: ["ignore", "pipe", "pipe", "ipc"],
    },
  );
  children.push(child);
  let stderr = "";
  child.stderr?.on(
    "data",
    /** Capture teardown warnings and errors from the isolated Node process. */
    (fragment: Buffer) => {
      stderr += fragment.toString();
    },
  );
  const exited = childExit(child);
  const deadline = AbortSignal.timeout(700);
  const terminated = childResult(child, "terminated", deadline);
  const frame = await Promise.race([
    waiting,
    terminated.then(
      /** Reject child completion before receiving its active native wait frame. */
      () => {
        throw new Error("worker terminated before a native wait was received");
      },
    ),
  ]);
  const closed = socketClosed(frame.socket, deadline);
  child.send("terminate");
  expect(await terminated).toMatchObject({ kind: "terminated", code: 1 });
  await closed;
  child.send("socket-retired");
  expectCleanChild(await exited, stderr, "worker");
  expect(
    peer.traffic.map(
      /** Compare the real warm, wait, and post-termination sibling request sequence. */
      (request) => request.operation,
    ),
  ).toEqual([0, 2, 0, 27, 2]);
}

test("worker termination drains active native requests with one libuv worker", workerTermination);

/** Preserve a request's rejection for context assertions while rejecting unexpected native success. */
function nativeFailure<T>(request: Promise<T>): Promise<unknown> {
  return request.then(
    /** Reject successful delivery from a request whose failure is this witness's required outcome. */
    () => {
      throw new Error("native request unexpectedly succeeded");
    },
    /** Retain the original classified native failure without widening its asserted context. */
    (error: unknown) => error,
  );
}

/** Require a complete native frame before the associated request can retire. */
function receivedBeforeRetirement(
  frame: Promise<NativeFrame>,
  request: Promise<unknown>,
): Promise<NativeFrame> {
  /** Preserve an early request outcome as a missing-frame failure instead of hanging the fixture. */
  function retired(value: unknown): never {
    throw new Error(`native request retired before its complete frame: ${String(value)}`);
  }
  return Promise.race([frame, request.then(retired, retired)]);
}

/** Cancel and expire complete native query frames without poisoning subsequent sibling requests. */
async function runningQueryCancellation(): Promise<void> {
  let signalCancelled: ((frame: NativeFrame) => void) | undefined;
  let signalExpired: ((frame: NativeFrame) => void) | undefined;
  const cancelledFrame = new Promise<NativeFrame>(
    /** Install the running-cancellation barrier before its query can reach the peer. */
    (resolve) => {
      signalCancelled = resolve;
    },
  );
  const expiredFrame = new Promise<NativeFrame>(
    /** Install the receive-deadline barrier before its separate query is admitted. */
    (resolve) => {
      signalExpired = resolve;
    },
  );
  let queries = 0;
  const peer = await startPeer(
    /** Alternate complete withheld queries and successful replies using one negotiated catalog. */
    (frame) => {
      if (frame.operation === 0) {
        sendReply(frame, sessionCatalog());
        return;
      }
      if (frame.operation !== 2 || !frame.payload.equals(nativeString(owner))) {
        throw new Error("invalid running owner-qualified session query");
      }
      queries += 1;
      if (queries === 2) signalCancelled?.(frame);
      else if (queries === 4) signalExpired?.(frame);
      else sendReply(frame, Buffer.alloc(4));
    },
  );
  const connection = new ServerConnection(peer.endpoint);
  try {
    expect(await connection.sessions()).toEqual([]);
    const controller = new AbortController();
    const cancelled = nativeFailure(connection.sessions({ signal: controller.signal }));
    const running = await receivedBeforeRetirement(cancelledFrame, cancelled);
    const retired = socketClosed(running.socket);
    controller.abort("cancel-complete-query");
    expect(await cancelled).toMatchObject({
      code: "cancelled",
      operation: "session.list",
      serverInstance: owner,
      effects: "none",
    });
    await retired;
    expect(await connection.sessions()).toEqual([]);
    const expired = nativeFailure(connection.sessions({ timeoutMs: 120 }));
    const timed = await receivedBeforeRetirement(expiredFrame, expired);
    const timedRetired = socketClosed(timed.socket);
    expect(await expired).toMatchObject({
      code: "timeout",
      operation: "session.list",
      serverInstance: owner,
      effects: "none",
    });
    await timedRetired;
    expect(await connection.sessions()).toEqual([]);
    expect(
      peer.traffic.map(
        /** Compare complete cancellation, expiry, and sibling-query frame identities. */
        (frame) => frame.operation,
      ),
    ).toEqual([0, 2, 2, 2, 2, 2]);
  } finally {
    await connection.closeAsync();
  }
}

test(
  "running query cancellation and deadline retire actual native sockets",
  runningQueryCancellation,
);

/** Reject a mutation whose admission deadline expired in the worker queue without sending its frame. */
async function queuedDeadline(): Promise<void> {
  let signalHeld: ((frame: NativeFrame) => void) | undefined;
  const held = new Promise<NativeFrame>(
    /** Capture the occupying native query before admitting a shorter-lived queued mutation. */
    (resolve) => {
      signalHeld = resolve;
    },
  );
  let queries = 0;
  const peer = await startPeer(
    /** Keep one query active until the deadline-contract timer releases its reply. */
    (frame) => {
      if (frame.operation === 0) {
        sendReply(frame, sessionCatalog());
        return;
      }
      if (frame.operation !== 2 || !frame.payload.equals(nativeString(owner))) {
        throw new Error("expired queued mutation reached the native peer");
      }
      queries += 1;
      if (queries === 2) signalHeld?.(frame);
      else sendReply(frame, Buffer.alloc(4));
    },
  );
  const connection = new ServerConnection(peer.endpoint, { requestWorkers: 1 });
  let active: Promise<unknown> | undefined;
  let frame: NativeFrame | undefined;
  let release: NodeJS.Timeout | undefined;
  try {
    expect(await connection.sessions()).toEqual([]);
    active = connection.sessions();
    frame = await receivedBeforeRetirement(held, active);
    const expired = nativeFailure(connection.renameSession(1n, "must-not-send", { timeoutMs: 20 }));
    const occupying = frame;
    release = setTimeout(
      /** Release the holder after the admitted mutation's twenty-millisecond native budget expires. */
      () => sendReply(occupying, Buffer.alloc(4)),
      60,
    );
    expect(await expired).toMatchObject({
      code: "timeout",
      operation: "session.rename",
      serverInstance: owner,
      effects: "none",
    });
    expect(await active).toEqual([]);
    expect(await connection.sessions()).toEqual([]);
    expect(
      peer.traffic.map(
        /** Require the exact handshake and three queries without any queued mutation frame. */
        (request) => request.operation,
      ),
    ).toEqual([0, 2, 2, 2]);
  } finally {
    clearTimeout(release);
    if (frame && !frame.socket.destroyed && !frame.socket.writableEnded) {
      sendReply(frame, Buffer.alloc(4));
    }
    await connection.closeAsync();
    await active;
  }
}

test("admission deadline expires queued mutation before any native frame", queuedDeadline);

/** Forward one exact request to the real C++ daemon and retain its complete native reply. */
async function forwardToDaemon(frame: NativeFrame, endpoint: string): Promise<NativeFrame> {
  const backend = createConnection(endpoint + ".native");
  sockets.add(backend);
  backend.once(
    "close",
    /** Release this backend socket from the owned transport cleanup set. */
    () => sockets.delete(backend),
  );
  backend.on(
    "error",
    /** Preserve backend transport failures for the mandatory native-fixture assertion. */
    (error: Error) => failures.push(error),
  );
  const reply = readFrame(backend);
  backend.write(nativePacket(frame.operation, frame.payload));
  try {
    const received = await reply;
    if (received.operation !== frame.operation) {
      throw new Error("daemon changed the forwarded native operation identity");
    }
    return received;
  } finally {
    backend.destroy();
  }
}

/** Keep sanitizer runtime settings without injecting preload into the daemon's shell programs. */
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

/** Start an owned real C++ daemon and require its explicit native-socket readiness signal. */
async function startDaemon(): Promise<{ endpoint: string; child: ChildProcess }> {
  const directory = mkdtempSync(join(tmpdir(), "tmux-node-proxy-"));
  directories.push(directory);
  const endpoint = join(directory, "server");
  const executable = process.env.TMUX_CXX_DAEMON;
  if (!executable) throw new Error("TMUX_CXX_DAEMON is required");
  const child = spawn(executable, ["serve", "--socket", endpoint, "--ready-fd", "3"], {
    stdio: ["ignore", "pipe", "pipe", "pipe"],
    env: daemonEnvironment(),
  });
  children.push(child);
  await new Promise<void>(
    /** Observe startup readiness and failure before exposing the daemon's native endpoint. */
    (resolve, reject) => {
      const ready = child.stdio[3];
      if (!ready) {
        reject(new Error("owned proxy daemon has no readiness pipe"));
        return;
      }
      /** Detach startup-only listeners once the daemon's state is known. */
      function cleanup(): void {
        child.off("error", failed);
        child.off("exit", exited);
        ready?.off("data", signalled);
      }
      /** Preserve process startup failures without leaving readiness subscriptions alive. */
      function failed(error: Error): void {
        cleanup();
        reject(error);
      }
      /** Reject daemon exit before the endpoint's readiness byte was observed. */
      function exited(code: number | null): void {
        cleanup();
        reject(new Error(`owned proxy daemon exited before readiness: ${code}`));
      }
      /** Accept only the daemon's exact documented readiness byte. */
      function signalled(bytes: Buffer): void {
        cleanup();
        if (bytes.equals(Buffer.from("R"))) resolve();
        else reject(new Error("invalid proxy daemon readiness byte"));
      }
      child.once("error", failed);
      child.once("exit", exited);
      ready.once("data", signalled);
    },
  );
  return { endpoint, child };
}

/** Cancel a committed mutation's withheld reply while retaining honest uncertainty and exactly one server effect. */
async function committedMutationCancellation(): Promise<void> {
  const daemon = await startDaemon();
  const observer = new ServerConnection(daemon.endpoint);
  let connection: InstanceType<typeof ServerConnection> | undefined;
  try {
    const session = await observer.createSession("before-lost-reply", "/bin/cat");
    const hookOwner = { kind: "session" as const, session: session.id };
    await observer.setHook(hookOwner, "session-renamed", "has-session -t missing-hook-target");
    await observer.setHookMember(
      hookOwner,
      "session-renamed",
      7,
      "wait-for -S lost-reply-hook-done",
    );
    const baseline = (await observer.observeSessions()).nextEvent;
    let signalCommitted: ((frame: NativeFrame) => void) | undefined;
    const committed = new Promise<NativeFrame>(
      /** Install commit observation before the proxied request can reach the real daemon. */
      (resolve) => {
        signalCommitted = resolve;
      },
    );
    const forwarded: number[] = [];
    const peer = await startPeer(
      /** Forward real daemon traffic and withhold only the confirmed successful mutation reply. */
      async (frame) => {
        if (frame.operation !== 0 && frame.operation !== 3) {
          throw new Error("mutation proxy received an unexpected native operation");
        }
        if (frame.operation === 3) {
          const identity = Buffer.alloc(8);
          identity.writeBigUInt64LE(session.id);
          const expected = Buffer.concat([
            nativeString(baseline.serverInstance),
            identity,
            nativeString("committed-lost-reply"),
          ]);
          if (!frame.payload.equals(expected))
            throw new Error("mutation proxy received different rename arguments");
        }
        forwarded.push(frame.operation);
        const reply = await forwardToDaemon(frame, daemon.endpoint);
        const envelope = Buffer.concat([nativeString(baseline.serverInstance), Buffer.alloc(6)]);
        if (!reply.payload.subarray(0, envelope.length).equals(envelope)) {
          throw new Error("real daemon did not confirm the forwarded operation's success");
        }
        if (frame.operation === 0) frame.socket.end(nativePacket(reply.operation, reply.payload));
        else signalCommitted?.(frame);
      },
    );
    connection = new ServerConnection(peer.endpoint);
    const controller = new AbortController();
    const cancelled = nativeFailure(
      connection.renameSession(session.id, "committed-lost-reply", {
        signal: controller.signal,
      }),
    );
    const frame = await receivedBeforeRetirement(committed, cancelled);
    const retired = socketClosed(frame.socket);
    expect((await observer.sessions())[0].name).toBe("committed-lost-reply");
    const changes = await observer.readSessionEvents(baseline);
    expect(changes.records).toHaveLength(1);
    expect(changes.records[0].event).toMatchObject({
      kind: "session_renamed",
      session: session.id,
      name: "committed-lost-reply",
    });
    controller.abort("cancel-withheld-committed-reply");
    expect(await cancelled).toMatchObject({
      code: "cancelled",
      operation: "session.rename",
      serverInstance: baseline.serverInstance,
      effects: "possible",
    });
    await retired;
    expect(forwarded).toEqual([0, 3]);
    expect(
      peer.traffic.map(
        /** Require the actual handshake and one mutation without any retry frame. */
        (request) => request.operation,
      ),
    ).toEqual([0, 3]);
    expect((await observer.sessions())[0].name).toBe("committed-lost-reply");
    expect((await observer.readSessionEvents(baseline)).records).toHaveLength(1);
    await observer.waitForSignal("lost-reply-hook-done", 500);
    const diagnostics = await observer.hookDiagnostics();
    expect(diagnostics.records).toHaveLength(1);
    expect(diagnostics.records[0]).toMatchObject({
      hook: "session-renamed",
      subject: { kind: "session", id: session.id, name: "committed-lost-reply" },
      error: { code: "not_found", effects: "possible" },
    });
  } finally {
    await connection?.closeAsync();
    await observer.closeAsync();
    const exited = childExit(daemon.child);
    daemon.child.kill("SIGTERM");
    expect(await exited).toBe(0);
  }
}

test(
  "committed mutation cancellation retains possible effects without retry",
  committedMutationCancellation,
);

/** Keep a temporary connection alive until its admitted native query is delivered despite explicit garbage collection. */
async function temporaryConnectionGc(): Promise<void> {
  let signalHeld: ((frame: NativeFrame) => void) | undefined;
  const held = new Promise<NativeFrame>(
    /** Install the complete-query barrier before starting the isolated garbage-collection host. */
    (resolve) => {
      signalHeld = resolve;
    },
  );
  const peer = await startPeer(
    /** Complete negotiation and withhold the temporary connection's exact owner-qualified query. */
    (frame) => {
      if (frame.operation === 0) {
        sendReply(frame, sessionCatalog());
        return;
      }
      if (frame.operation !== 2 || !frame.payload.equals(nativeString(owner))) {
        throw new Error("temporary connection sent an unexpected native query");
      }
      signalHeld?.(frame);
    },
  );
  const script = String.raw`
const assert = require('node:assert/strict');
const config = JSON.parse(process.argv[2]);
const tmux = require(config.module);
/** Preserve successful query delivery without retaining the JavaScript connection wrapper. */
function succeeded(sessions) { return { ok: true, sessions }; }
/** Preserve premature native cancellation without generating an unhandled promise rejection. */
function rejected(error) {
  return { ok: false, name: error.name, code: error.code, operation: error.operation,
           effects: error.effects, message: error.message };
}
/** Subscribe to the parent's next phase command before awaiting further native traffic. */
function command(resolve) { process.once('message', resolve); }
/** Advance one event-loop turn so native garbage-collection finalizers can run. */
function turn(resolve) { setImmediate(resolve); }
/** Force collection after the full query frame while retaining only its pending promise. */
async function main() {
  assert.equal(typeof global.gc, 'function');
  const control = new WeakRef({ sentinel: true });
  const pending = new tmux.ServerConnection(config.endpoint).sessions().then(succeeded, rejected);
  await new Promise(command);
  global.gc();
  await new Promise(turn);
  global.gc();
  await new Promise(turn);
  const controlGone = control.deref() === undefined;
  process.send({ kind: 'collected', controlGone });
  await new Promise(command);
  process.send({ kind: 'completed', outcome: await pending });
  process.disconnect();
}
/** Report host failures while preserving the parent's ownership of forced cleanup. */
function failed(error) {
  process.send({ kind: 'failed', error: String(error) });
  process.exitCode = 1;
}
main().catch(failed);
`;
  const child = spawn(
    process.execPath,
    [
      "--expose-gc",
      ownedScript("gc-host", script),
      JSON.stringify({
        module: require.resolve("../index.cjs"),
        endpoint: peer.endpoint,
      }),
    ],
    { env: { ...process.env }, stdio: ["ignore", "pipe", "pipe", "ipc"] },
  );
  children.push(child);
  let stderr = "";
  child.stderr?.on(
    "data",
    /** Capture isolated collection and native-cleanup warnings for an explicit empty-stderr check. */
    (fragment: Buffer) => {
      stderr += fragment.toString();
    },
  );
  const exited = childExit(child);
  const deadline = AbortSignal.timeout(700);
  const collected = childResult(child, "collected", deadline);
  const completed = childResult(child, "completed", deadline);
  const frame = await Promise.race([
    held,
    Promise.all([collected, completed]).then(
      /** Reject host completion that precedes its required complete native query frame. */
      () => {
        throw new Error("GC host completed without an admitted query frame");
      },
    ),
  ]);
  child.send("collect");
  expect(await collected).toMatchObject({ kind: "collected", controlGone: true });
  if (!frame.socket.destroyed && !frame.socket.writableEnded) sendReply(frame, Buffer.alloc(4));
  child.send("reply-sent");
  expect(await completed).toEqual({ kind: "completed", outcome: { ok: true, sessions: [] } });
  expectCleanChild(await exited, stderr, "gc");
  expect(
    peer.traffic.map(
      /** Require one handshake and one query without connection recreation or retry. */
      (request) => request.operation,
    ),
  ).toEqual([0, 2]);
}

test("temporary connection survives GC through native query delivery", temporaryConnectionGc);

/** Advertise only the native copy query exercised by source-alternative delivery. */
function copyModeCatalog(): Buffer {
  const header = Buffer.alloc(18);
  header.writeUInt16LE(2);
  header.writeUInt32LE(1048576, 2);
  header.writeBigUInt64LE(65536n, 6);
  header.writeUInt32LE(1, 14);
  const operation = Buffer.alloc(2);
  operation.writeUInt16LE(49);
  const attributes = Buffer.alloc(10);
  attributes.writeBigUInt64LE(65536n, 2);
  return Buffer.concat([header, operation, nativeString("pane.copy_mode"), attributes]);
}

/** Retain source tags and exact revisions inside a complete bounded native copy snapshot. */
function copyModePayload(source: Buffer): Buffer {
  const identity = Buffer.alloc(18);
  identity.writeBigUInt64LE(1n);
  identity.writeBigUInt64LE(1n, 8);
  identity.writeUInt16LE(1, 16);
  const geometry = Buffer.alloc(24);
  geometry.writeUInt32LE(1);
  geometry.writeUInt32LE(3, 4);
  geometry.writeUInt32LE(1, 8);
  return Buffer.concat([
    nativeString(owner),
    identity,
    geometry,
    source,
    Buffer.alloc(10),
    nativeString("abc"),
  ]);
}

/** Deliver one concrete source through the actual addon without losing revision bits. */
async function copyModeSourceAlternative(
  kind: "program_history" | "command_output",
): Promise<void> {
  const revision = (1n << 63n) + 17n;
  const source = Buffer.alloc(kind === "program_history" ? 20 : 14);
  source.writeUInt16LE(kind === "program_history" ? 0 : 1);
  source.writeBigUInt64LE(revision, 2);
  if (kind === "program_history") source.writeUInt16LE(1, 16);
  else {
    source.writeUInt16LE(1, 10);
    source.writeUInt16LE(1, 12);
  }
  const peer = await startPeer(
    /** Return the declared native catalog and the source-qualified copy query result. */
    (frame) => {
      if (frame.operation === 0) {
        sendReply(frame, copyModeCatalog());
        return;
      }
      expect(frame.operation).toBe(49);
      const pane = Buffer.alloc(8);
      pane.writeBigUInt64LE(1n);
      expect(frame.payload).toEqual(Buffer.concat([nativeString(owner), pane]));
      sendReply(frame, copyModePayload(source));
    },
  );
  const connection = new ServerConnection(peer.endpoint);
  try {
    const snapshot = await connection.copyMode(1n);
    if (snapshot.mode === null) throw new Error("native copy source lost its mode");
    expect(snapshot.mode).not.toHaveProperty("sourceRevision");
    expect(snapshot.mode.source).toEqual(
      kind === "program_history"
        ? {
            kind,
            revision,
            historyLines: 0,
            alternateScreen: false,
            complete: true,
            historyGap: false,
          }
        : { kind, revision, complete: true, prefixDiscarded: true },
    );
  } finally {
    await connection.closeAsync();
  }
}

test.each(["program_history", "command_output"] as const)(
  "copy source %s retains its closed shape and exact revision",
  copyModeSourceAlternative,
);
