"""Synchronous native control with bounded asyncio subscription lifetimes."""

from __future__ import annotations

from typing import Self

from ._native import NativeRequestScope, SessionEventStream
from ._native import ServerConnection as _NativeServerConnection
from .async_request_scheduler import AsyncRequestScheduler
from .session_event_stream import AsyncSessionEventStream


class ServerConnection(_NativeServerConnection):
    """Control one persistent server synchronously and own optional asynchronous observers."""

    def __init__(self, socket: str) -> None:
        """Retain the native endpoint without starting a server or scheduling worker threads."""
        super().__init__(socket)
        self._async_scheduler: AsyncRequestScheduler | None = None

    async def subscribe_sessions_async(self) -> AsyncSessionEventStream:
        """Create a bounded asynchronous observer without blocking its event loop."""
        if self._async_scheduler is None:
            self._async_scheduler = AsyncRequestScheduler(self)
        scheduler = self._async_scheduler

        def subscribe(scope: NativeRequestScope) -> SessionEventStream:
            """Establish session observation through the subscription's scoped native request."""
            return scheduler.scoped_connection(scope).subscribe_sessions()

        stream = await scheduler.submit(
            "session.observe", subscribe, abandon=SessionEventStream.close
        )
        return AsyncSessionEventStream(stream, scheduler=scheduler)

    def close(self) -> None:
        """
        Close native admission and signal asynchronous observers while preserving server entities.
        """
        super().close()
        if self._async_scheduler is not None:
            self._async_scheduler.close()

    async def aclose(self) -> None:
        """Drain this facade's asynchronous observers after closing shared native admission."""
        self.close()
        if self._async_scheduler is not None:
            await self._async_scheduler.aclose()

    def __enter__(self) -> Self:
        """Borrow synchronous control without transferring persistent server ownership."""
        return self

    def __exit__(
        self, exc_type: object | None, exc_value: object | None, traceback: object | None
    ) -> None:
        """Close synchronous admission without suppressing the context exception."""
        self.close()

    async def __aenter__(self) -> Self:
        """Borrow native control while retaining explicitly created asynchronous observers."""
        return self

    async def __aexit__(
        self, exc_type: object | None, exc_value: object | None, traceback: object | None
    ) -> None:
        """Drain asynchronous observers without suppressing the context exception."""
        await self.aclose()
