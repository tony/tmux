"""Asyncio delivery for one C++-owned session event cursor and draining read lifetime."""

from __future__ import annotations

import asyncio
from collections.abc import AsyncIterator
from typing import Self

from ._native import (
    NativeRequestEffects,
    NativeRequestScope,
    SessionEventGap,
    SessionEventRecord,
    SessionEventStream,
    SessionObservation,
    TmuxError,
)
from .async_request_scheduler import AsyncRequestScheduler

type SessionEventStreamItem = SessionEventRecord | SessionEventGap


class AsyncSessionEventStream:
    """Adapt one independently cancellable native observer to its captured event loop."""

    __slots__ = ("__weakref__", "_closed", "_owns_scheduler", "_pending", "_scheduler", "_stream")

    def __init__(
        self, stream: SessionEventStream, *, scheduler: AsyncRequestScheduler | None = None
    ) -> None:
        """
        Adopt one native observer and share bounded scheduling when its connection supplied an
        owner.
        """
        self._stream = stream
        self._owns_scheduler = scheduler is None
        self._scheduler = scheduler or AsyncRequestScheduler(
            None,
            max_pending=1,
            request_workers=1,
            wait_workers=1,
            server_instance=stream.initial.next_event.server_instance,
        )
        self._pending: asyncio.Future[None] | None = None
        self._closed = False
        self._scheduler.track_stream(self)

    @property
    def initial(self) -> SessionObservation:
        """Copy the atomic native baseline established before this observer became visible."""
        return self._stream.initial

    async def next(self, timeout_ms: int = 500) -> SessionEventStreamItem | None:
        """
        Await one event while retaining exclusive read admission until native completion drains.
        """
        loop = self._scheduler.bind_loop()
        if self._closed:
            raise self._scheduler._error(
                "session.wait_events",
                "closed",
                "session event stream is closed",
                NativeRequestEffects.NONE,
            )
        if self._pending is not None:
            raise RuntimeError("SessionEventStream already has a pending read")
        if (
            isinstance(timeout_ms, bool)
            or not isinstance(timeout_ms, int)
            or not 1 <= timeout_ms <= 750
        ):
            raise ValueError("timeout_ms must be an integer from 1 through 750")
        self._pending = loop.create_future()

        def invoke(scope: NativeRequestScope) -> SessionEventStreamItem | None:
            """Read or recover the native cursor within this submission's original deadline."""
            return self._stream.next(timeout_ms, scope)

        try:
            return await self._scheduler.submit("session.wait_events", invoke, may_wait=True)
        except asyncio.CancelledError:
            self.close()
            raise
        finally:
            self._pending.set_result(None)
            self._pending = None

    async def events(self, timeout_ms: int = 500) -> AsyncIterator[SessionEventStreamItem]:
        """Yield native events and explicit recovery gaps until this observer closes."""
        while not self._closed:
            try:
                item = await self.next(timeout_ms)
            except TmuxError as error:
                if self._closed and error.code in {"cancelled", "closed"}:
                    return
                raise
            if item is not None:
                yield item

    def __aiter__(self) -> AsyncIterator[SessionEventStreamItem]:
        """Create a pull-driven iterator over this observer's independently owned cursor."""
        return self.events()

    def close(self) -> None:
        """Interrupt this observer without cancelling sibling streams or destroying sessions."""
        self._closed = True
        self._stream.close()
        if self._owns_scheduler:
            self._scheduler.close()

    async def aclose(self) -> None:
        """
        Drain an admitted read through repeated cancellation before completing observer closure.
        """
        self._scheduler.bind_loop()
        self.close()
        pending = self._pending
        cancellation: asyncio.CancelledError | None = None
        if pending is not None:
            while not pending.done():
                try:
                    await asyncio.shield(pending)
                except asyncio.CancelledError as error:
                    if cancellation is None:
                        cancellation = error
            pending.result()
        if self._owns_scheduler:
            try:
                await self._scheduler.aclose()
            except asyncio.CancelledError as error:
                if cancellation is None:
                    cancellation = error
        if cancellation is not None:
            raise cancellation

    async def __aenter__(self) -> Self:
        """Bind this observer to its current event loop without changing server ownership."""
        self._scheduler.bind_loop()
        return self

    async def __aexit__(
        self, exc_type: object | None, exc_value: object | None, traceback: object | None
    ) -> None:
        """Drain the observer without suppressing its context exception."""
        await self.aclose()
