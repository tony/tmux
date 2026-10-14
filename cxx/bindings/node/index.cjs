"use strict";

const { resolve } = require("node:path");
const { addAbortListener } = require("node:events");
const { installSessionEventStream } = require("./session_event_stream.cjs");
const promiseWithResolvers = Promise.withResolvers.bind(Promise);

/**
 * Create promise resolvers whose native references can be released during environment teardown.
 * @returns {{promise: Promise<unknown>, resolve: (value: unknown) => void, reject: (reason: unknown) => void}} Retained request settlement handles.
 */
function createRequestPromise() {
  return promiseWithResolvers();
}

/** @type {Parameters<typeof installSessionEventStream>[0] & {
 * configureRequestRuntime: (
 * listener: typeof addAbortListener,
 * promiseFactory: typeof createRequestPromise
 * ) => void
 * }} */
// oxlint-disable-next-line typescript/no-unsafe-assignment -- Node has no typed native loader; generated declarations and real-addon tests verify the boundary.
const native = require(
  process.env.TMUX_CXX_ADDON ? resolve(process.env.TMUX_CXX_ADDON) : "./dist/tmux_cxx.node",
);

native.configureRequestRuntime(addAbortListener, createRequestPromise);
Reflect.deleteProperty(native, "configureRequestRuntime");
installSessionEventStream(native);

/**
 * Drain connection work during asynchronous resource disposal.
 * @this {import("tmux-cxx").ServerConnection}
 * @returns {Promise<void>} Completed native request and delivery drainage.
 */
function asyncDispose() {
  return this.closeAsync();
}

Object.defineProperty(native.ServerConnection.prototype, Symbol.asyncDispose, {
  value: asyncDispose,
});
module.exports = native;
