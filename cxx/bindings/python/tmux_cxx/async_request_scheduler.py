"""Bound Python scheduling while C++ owns each request's cancellation, deadline, and effects."""

from __future__ import annotations

import asyncio
import contextvars
import threading
import weakref
from collections.abc import Callable
from concurrent.futures import Future, ThreadPoolExecutor
from contextlib import suppress
from dataclasses import dataclass
from typing import TYPE_CHECKING

from ._native import NativeRequestEffects, NativeRequestScope, ServerConnection, TmuxError

if TYPE_CHECKING:
    from .session_event_stream import AsyncSessionEventStream


class RequestCancelledError(asyncio.CancelledError):
    """Retain native request context after cancellation has drained its worker."""

    def __init__(
        self,
        *arguments: object,
        operation: str,
        server_instance: str,
        effects: NativeRequestEffects,
    ) -> None:
        """Preserve cancellation arguments and attach finalized native effect observations."""
        super().__init__(*arguments)
        self.operation = operation
        self.server_instance = server_instance
        self.effects = effects


@dataclass(eq=False, slots=True)
class _RequestControl:
    """Retain cancellation and retirement without erasing a request's typed result."""

    operation: str
    scope: NativeRequestScope
    retired: asyncio.Future[None]
    cancel_worker: Callable[[], bool] | None = None
    abandoned: bool = False
    disposed: bool = False

    def cancel(self) -> None:
        """Stop native traffic and remove queued work without affecting sibling requests."""
        self.scope.cancel()
        if self.cancel_worker is not None:
            self.cancel_worker()


class AsyncRequestScheduler:
    """Own bounded request workers, captured-loop delivery, and explicit draining shutdown."""

    def __init__(
        self,
        connection: ServerConnection | None,
        *,
        timeout_ms: int = 900,
        max_pending: int = 16,
        request_workers: int = 2,
        wait_workers: int = 2,
        server_instance: str = "",
    ) -> None:
        """Configure lazy worker pools without opening sockets or starting a daemon."""
        if isinstance(timeout_ms, bool) or not isinstance(timeout_ms, int):
            raise ValueError("timeout_ms must be an integer between 1 and 900")
        NativeRequestScope(timeout_ms)
        for value in (max_pending, request_workers, wait_workers):
            if isinstance(value, bool) or not isinstance(value, int) or value < 1:
                raise ValueError("async request limits must be positive integers")
        self._connection = connection
        self._timeout_ms = timeout_ms
        self._max_pending = max_pending
        self._server_instance = server_instance
        self._requests = ThreadPoolExecutor(request_workers, thread_name_prefix="tmux-cxx-request")
        self._waits = ThreadPoolExecutor(wait_workers, thread_name_prefix="tmux-cxx-observation")
        self._loop: asyncio.AbstractEventLoop | None = None
        self._lock = threading.Lock()
        self._pending: set[_RequestControl] = set()
        self._streams: weakref.WeakSet[AsyncSessionEventStream] = weakref.WeakSet()
        self._closed = False
        self._close_task: asyncio.Task[None] | None = None

    def bind_loop(self) -> asyncio.AbstractEventLoop:
        """Capture the first running loop and reject cross-loop use before admission."""
        loop = asyncio.get_running_loop()
        with self._lock:
            if self._loop is None:
                self._loop = loop
            elif self._loop is not loop:
                raise RuntimeError("async connection belongs to another event loop")
        return loop

    def scoped_connection(self, scope: NativeRequestScope) -> ServerConnection:
        """Borrow shared identity through a request-local native connection view."""
        if self._connection is None:
            raise RuntimeError("a standalone stream has no connection facade")
        return self._connection.scoped_request(scope)

    def observed_server_instance(self) -> str:
        """Copy known ownership without negotiating or inventing a server identity."""
        if self._connection is not None:
            return self._connection.observed_server_instance()
        return self._server_instance

    def _error(
        self, operation: str, code: str, message: str, effects: NativeRequestEffects
    ) -> TmuxError:
        """
        Attach canonical request context to local scheduling failures without changing wire errors.
        """
        error = TmuxError(message)
        error.code = code
        error.operation = operation
        error.server_instance = self.observed_server_instance()
        error.effects = effects
        return error

    async def submit[T](
        self,
        operation: str,
        invoke: Callable[[NativeRequestScope], T],
        *,
        may_wait: bool = False,
        abandon: Callable[[T], None] | None = None,
    ) -> T:
        """
        Admit one typed request through delivery and drain its worker before reporting cancellation.
        """
        loop = self.bind_loop()
        result: asyncio.Future[T] = loop.create_future()
        retired: asyncio.Future[None] = loop.create_future()
        worker_context = contextvars.copy_context()
        delivery_context = worker_context.copy()
        with self._lock:
            if self._closed:
                raise self._error(
                    operation, "closed", "async connection is closed", NativeRequestEffects.NONE
                )
            if len(self._pending) >= self._max_pending:
                raise self._error(
                    operation,
                    "backpressure",
                    "async request capacity is full",
                    NativeRequestEffects.NONE,
                )
            control = _RequestControl(operation, NativeRequestScope(self._timeout_ms), retired)
            self._pending.add(control)
            executor = self._waits if may_wait else self._requests

            def execute() -> T:
                """Reject inactive native scopes before invoking a queued typed operation."""
                if control.scope.cancelled():
                    raise self._error(
                        operation,
                        "cancelled",
                        "async request was cancelled",
                        control.scope.effects(),
                    )
                if control.scope.expired():
                    raise self._error(
                        operation,
                        "timeout",
                        "native request deadline expired in the async queue",
                        control.scope.effects(),
                    )
                return invoke(control.scope)

            def execute_in_context() -> T:
                """Run the typed operation with this admission's captured context variables."""
                return worker_context.run(execute)

            try:
                worker = executor.submit(execute_in_context)
            except BaseException:
                self._pending.remove(control)
                control.scope.cancel()
                raise
            control.cancel_worker = worker.cancel

        def complete(completed: Future[T]) -> None:
            """
            Deliver native completion on the captured loop or retire resources after loop loss.
            """
            try:
                loop.call_soon_threadsafe(
                    self._deliver, control, completed, result, abandon, context=delivery_context
                )
            except RuntimeError:
                self.close()
                self._discard(control, completed, abandon)
                with self._lock:
                    self._pending.discard(control)

        worker.add_done_callback(complete)
        try:
            return await asyncio.shield(result)
        except asyncio.CancelledError as cancellation:
            control.abandoned = True
            control.cancel()
            await self._await_retirement(retired)
            if result.done() and not result.cancelled():
                try:
                    value = result.result()
                except BaseException:
                    pass
                else:
                    if abandon is not None and not control.disposed:
                        abandon(value)
                        control.disposed = True
            raise RequestCancelledError(
                *cancellation.args,
                operation=operation,
                server_instance=self.observed_server_instance(),
                effects=control.scope.effects(),
            ) from None

    def _discard[T](
        self, control: _RequestControl, worker: Future[T], abandon: Callable[[T], None] | None
    ) -> None:
        """Consume an undeliverable worker result and close any returned observer resource."""
        if worker.cancelled():
            return
        try:
            value = worker.result()
        except BaseException:
            return
        if abandon is not None and not control.disposed:
            abandon(value)
            control.disposed = True

    def _deliver[T](
        self,
        control: _RequestControl,
        worker: Future[T],
        result: asyncio.Future[T],
        abandon: Callable[[T], None] | None,
    ) -> None:
        """Settle one typed result before releasing its admission slot and retirement barrier."""
        try:
            if control.abandoned:
                self._discard(control, worker, abandon)
                result.cancel()
                return
            if worker.cancelled():
                result.set_exception(
                    self._error(
                        control.operation,
                        "cancelled",
                        "async request was cancelled",
                        control.scope.effects(),
                    )
                )
                return
            try:
                value = worker.result()
            except BaseException as error:
                if isinstance(error, TmuxError):
                    error.effects = control.scope.effects()
                result.set_exception(error)
            else:
                result.set_result(value)
        finally:
            with self._lock:
                self._pending.discard(control)
            if not control.retired.done():
                control.retired.set_result(None)

    async def _await_retirement(self, retired: asyncio.Future[None]) -> None:
        """
        Retain native cleanup through repeated cancellation without erasing caller cancellation
        counts.
        """
        while not retired.done():
            try:
                await asyncio.shield(retired)
            except asyncio.CancelledError:
                continue
        retired.result()

    def track_stream(self, stream: AsyncSessionEventStream) -> None:
        """Retain a weak closure route for an independently owned session observer."""
        with self._lock:
            closed = self._closed
            if not closed:
                self._streams.add(stream)
        if closed:
            stream.close()

    def close(self) -> None:
        """Stop admission and cancel owned requests and observers without joining workers."""
        with self._lock:
            if self._closed:
                return
            self._closed = True
            pending = tuple(self._pending)
            streams = tuple(self._streams)
        if self._connection is not None:
            ServerConnection.close(self._connection)
        for control in pending:
            control.cancel()
        for stream in streams:
            stream.close()
        self._requests.shutdown(wait=False, cancel_futures=True)
        self._waits.shutdown(wait=False, cancel_futures=True)

    async def _drain(self) -> None:
        """Await native retirement and join both owned executors away from the event-loop thread."""
        self.close()
        loop = self.bind_loop()
        with self._lock:
            pending = tuple(control.retired for control in self._pending)
        if pending:
            retirement = asyncio.gather(*pending)
            while not retirement.done():
                try:
                    await asyncio.shield(retirement)
                except asyncio.CancelledError:
                    continue
            retirement.result()
        joined: asyncio.Future[None] = loop.create_future()

        def finish(error: BaseException | None) -> None:
            """Settle executor shutdown after all owned worker threads have joined."""
            if error is None:
                joined.set_result(None)
            else:
                joined.set_exception(error)

        def join_workers() -> None:
            """Join stopped executors without blocking their workers or the captured event loop."""
            failure: BaseException | None = None
            try:
                self._requests.shutdown(wait=True, cancel_futures=True)
                self._waits.shutdown(wait=True, cancel_futures=True)
            except BaseException as error:
                failure = error
            with suppress(RuntimeError):
                loop.call_soon_threadsafe(finish, failure)

        threading.Thread(target=join_workers, name="tmux-cxx-async-close").start()
        while not joined.done():
            try:
                await asyncio.shield(joined)
            except asyncio.CancelledError:
                continue
        joined.result()

    async def aclose(self) -> None:
        """Share one draining shutdown and re-raise caller cancellation after cleanup completes."""
        loop = self.bind_loop()
        if self._close_task is None:
            self._close_task = loop.create_task(self._drain())
        cancellation: asyncio.CancelledError | None = None
        while not self._close_task.done():
            try:
                await asyncio.shield(self._close_task)
            except asyncio.CancelledError as error:
                if cancellation is None:
                    cancellation = error
        self._close_task.result()
        if cancellation is not None:
            raise cancellation
