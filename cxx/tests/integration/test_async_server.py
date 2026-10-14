"""Exercise typed asyncio requests and draining lifetimes against owned C++ daemons."""

import asyncio
import inspect
import subprocess
import sys
import threading
import tomllib
from contextvars import ContextVar
from pathlib import Path

import pytest
import tmux_cxx


def test_async_operations_share_the_persistent_cpp_daemon(server: str) -> None:
    """
    Await typed entity mutations, zoom, real PTY traffic, and errors without owning server lifetime.
    """
    assert hasattr(tmux_cxx, "AsyncServerConnection"), "missing typed AsyncServerConnection"

    async def exercise() -> int:
        """
        Mutate one shared window through the asynchronous native facade and drain its local work.
        """
        async with tmux_cxx.AsyncServerConnection(server) as connection:
            exposure = Path(__file__).resolve().parents[2] / "api/exposure.toml"
            with exposure.open("rb") as source:
                operations = tomllib.load(source)["operations"]
            for operation in operations:
                assert inspect.iscoroutinefunction(
                    getattr(tmux_cxx.AsyncServerConnection, operation["method"])
                )
            session = await connection.create_session("async-product", "/bin/cat")
            second = await connection.split_pane(
                session.pane, tmux_cxx.PaneSplitOrientation.LEFT_RIGHT, "/bin/cat"
            )
            zoom = await connection.toggle_pane_zoom(session.pane)
            assert zoom.pane == session.pane and zoom.window == session.window
            assert (
                await connection.window_zoom(session.window)
            ).server_instance == zoom.server_instance
            await connection.select_pane(second.id, preserve_zoom=True)
            assert (await connection.window_zoom(session.window)).pane == second.id
            await connection.toggle_pane_zoom(session.pane)
            assert (await connection.window_zoom(session.window)).pane is None
            await connection.send_pane_input(session.pane, b"async-product-pty\n")
            assert b"async-product-pty\r\n" in await connection.wait_pane_output(
                session.pane, b"async-product-pty\r\n", 500
            )
            assert (
                await connection.read_pane_text(session.pane)
            ).server_instance == zoom.server_instance
            assert (await connection.copy_mode(session.pane)).mode is None
            with pytest.raises(tmux_cxx.TmuxError) as missing:
                await connection.rename_session(999999, "missing")
            assert missing.value.code == "not_found" and missing.value.operation == "session.rename"
        with pytest.raises(tmux_cxx.TmuxError) as closed:
            await connection.sessions()
        assert closed.value.code == "closed"
        return session.id

    identity = asyncio.run(exercise())
    with tmux_cxx.ServerConnection(server) as observer:
        assert observer.sessions()[0].id == identity


def test_async_wait_capacity_leaves_mutations_and_loop_responsive(server: str) -> None:
    """
    Saturated observation workers leave ordinary mutations and loop delivery able to make progress.
    """

    async def exercise() -> None:
        """
        Resolve three outstanding observations with one mutation on the same asynchronous
        connection.
        """
        async with tmux_cxx.AsyncServerConnection(server) as connection:
            session = await connection.create_session("async-waits", "/bin/cat")
            baseline = await connection.observe_sessions()
            waits = [
                asyncio.create_task(connection.wait_session_events(baseline.next_event, 500))
                for _ in range(3)
            ]
            progress = asyncio.Event()
            asyncio.get_running_loop().call_soon(progress.set)
            await progress.wait()
            assert all(not wait.done() for wait in waits)
            await connection.rename_session(session.id, "async-resolved")
            batches = await asyncio.gather(*waits)
            assert all(batch.records for batch in batches)
            assert all(
                batch.next_cursor.server_instance == baseline.next_event.server_instance
                for batch in batches
            )

    asyncio.run(exercise())


def test_wait_channels_keep_wait_workers_separate_and_locks_explicit(server: str) -> None:
    """Named waits allow ordinary requests, while connection disposal preserves acquired locks."""
    with tmux_cxx.ServerConnection(server) as owner:
        owner.signal_wait_channel("remembered")
        assert owner.wait_for_signal("remembered") is None
        owner.lock_wait_channel("shared-lock")

    async def exercise() -> None:
        """Release a blocked lock through the ordinary lane and consume a remembered signal."""
        async with tmux_cxx.AsyncServerConnection(
            server, request_workers=1, wait_workers=1
        ) as connection:
            for timeout_ms in (0, 751):
                with pytest.raises(tmux_cxx.TmuxError) as invalid:
                    await connection.wait_for_signal("invalid-timeout", timeout_ms)
                assert invalid.value.code == "invalid_argument"
                assert invalid.value.operation == "wait_channel.wait"
                assert invalid.value.effects == tmux_cxx.NativeRequestEffects.NONE
            blocked = asyncio.create_task(connection.lock_wait_channel("shared-lock"))
            admitted = asyncio.Event()
            asyncio.get_running_loop().call_soon(admitted.set)
            await admitted.wait()
            assert not blocked.done()
            await connection.signal_wait_channel("async-remembered")
            await connection.unlock_wait_channel("shared-lock")
            assert await blocked is None
            assert await connection.wait_for_signal("async-remembered") is None

    asyncio.run(exercise())
    with tmux_cxx.ServerConnection(server) as observer:
        with pytest.raises(tmux_cxx.TmuxError) as retained:
            observer.lock_wait_channel("shared-lock", 10)
        assert retained.value.code == "timeout"
        assert retained.value.operation == "wait_channel.lock"
        observer.unlock_wait_channel("shared-lock")
        observer.lock_wait_channel("shared-lock")
        observer.unlock_wait_channel("shared-lock")


def test_async_stream_cancellation_drains_and_rejects_other_loops(server: str) -> None:
    """Caller cancellation drains stream work and retains the original event-loop owner."""
    connection = tmux_cxx.AsyncServerConnection(server)

    async def exercise() -> None:
        """
        Cancel an admitted stream read, share draining closure, and retain cancellation semantics.
        """
        await connection.create_session("async-drain", "/bin/cat")
        stream = await connection.subscribe_sessions()
        pending = asyncio.create_task(stream.next())
        admitted = asyncio.Event()
        asyncio.get_running_loop().call_soon(admitted.set)
        await admitted.wait()
        pending.cancel()
        with pytest.raises(asyncio.CancelledError):
            await pending
        await stream.aclose()
        with pytest.raises(tmux_cxx.TmuxError) as closed:
            await stream.next()
        assert closed.value.code == "closed"
        closer = asyncio.create_task(connection.aclose())
        asyncio.get_running_loop().call_soon(closer.cancel)
        with pytest.raises(asyncio.CancelledError):
            await closer
        await connection.aclose()

    async def wrong_loop() -> None:
        """Reject reuse on another loop before attempting native request admission."""
        with pytest.raises(RuntimeError, match="event loop"):
            await connection.sessions()

    asyncio.run(exercise())
    asyncio.run(wrong_loop())


def test_async_loop_teardown_drains_live_request_and_close(server: str) -> None:
    """
    Interpreter loop teardown drains a live request and close without worker leaks or late future
    delivery.
    """
    script = """
import asyncio
import os
import sys
import threading
import tmux_cxx
from tmux_cxx.async_request_scheduler import AsyncRequestScheduler

async def main():
    \"\"\"Leave an event-held native worker and shutdown task for loop-wide cancellation.\"\"\"
    scheduler = AsyncRequestScheduler(tmux_cxx.ServerConnection(sys.argv[1]))
    loop = asyncio.get_running_loop()
    started = asyncio.Event()
    release = threading.Event()
    finished = threading.Event()

    def hold(scope):
        \"\"\"Hold native observation retirement until loop teardown releases it.\"\"\"
        observation = scheduler.scoped_connection(scope).observe_sessions()
        loop.call_soon_threadsafe(started.set)
        assert release.wait(0.7)
        finished.set()
        return observation

    async def request():
        \"\"\"Require retirement before returning a cancelled native submission.\"\"\"
        try:
            await scheduler.submit('session.observe', hold)
        except asyncio.CancelledError:
            assert finished.is_set(), 'request returned before worker retirement'
            raise

    async def release_on_cancel():
        \"\"\"Release the worker after loop-wide cancellation reaches every task.\"\"\"
        try:
            await loop.create_future()
        finally:
            loop.call_soon(release.set)

    asyncio.create_task(request())
    await started.wait()
    asyncio.create_task(release_on_cancel())
    asyncio.create_task(scheduler.aclose())
    closing = asyncio.Event()
    loop.call_soon(closing.set)
    await closing.wait()

before = len(os.listdir('/proc/self/fd'))
asyncio.run(main(), debug=True)
assert len(os.listdir('/proc/self/fd')) == before
assert not any(
    thread.name.startswith(('tmux-cxx-request', 'tmux-cxx-observation'))
    for thread in threading.enumerate()
)
"""
    completed = subprocess.run(
        [sys.executable, "-W", "error", "-c", script, server],
        capture_output=True,
        text=True,
        timeout=0.9,
    )
    assert completed.returncode == 0, completed.stderr
    assert not completed.stderr, completed.stderr


def test_async_expired_queue_preserves_effect_free_admission() -> None:
    """An event-held worker proves expired queued requests never enter their typed callback."""
    from tmux_cxx.async_request_scheduler import AsyncRequestScheduler

    async def exercise() -> None:
        """
        Expire one queued scope while an independently signalled worker owns ordinary capacity.
        """
        scheduler = AsyncRequestScheduler(None, timeout_ms=20, request_workers=1)
        loop = asyncio.get_running_loop()
        started = asyncio.Event()
        release = threading.Event()
        invoked = threading.Event()

        def hold(scope: tmux_cxx.NativeRequestScope) -> None:
            """
            Hold the existing worker until a loop timer explicitly releases this scheduler witness.
            """
            loop.call_soon_threadsafe(started.set)
            assert release.wait(0.7)

        def mutation(scope: tmux_cxx.NativeRequestScope) -> None:
            """Record an invalid callback entry after this native scope should have expired."""
            invoked.set()

        try:
            holder = asyncio.create_task(scheduler.submit("session.observe", hold))
            await started.wait()
            queued = asyncio.create_task(scheduler.submit("session.rename", mutation))
            loop.call_later(0.04, release.set)
            await holder
            with pytest.raises(tmux_cxx.TmuxError) as expired:
                await queued
            assert expired.value.code == "timeout"
            assert expired.value.operation == "session.rename"
            assert expired.value.effects == tmux_cxx.NativeRequestEffects.NONE
            assert not invoked.is_set()
        finally:
            release.set()
            await scheduler.aclose()

    asyncio.run(exercise())


def test_async_repeated_cancellation_retains_worker_and_close_drain() -> None:
    """
    Separate cancellation turns cannot release admission or finish closure before the held worker
    retires.
    """
    from tmux_cxx.async_request_scheduler import AsyncRequestScheduler

    async def exercise() -> None:
        """
        Interrupt request and shutdown waits twice while their shared retirement remains event-held.
        """
        scheduler = AsyncRequestScheduler(None, request_workers=1)
        loop = asyncio.get_running_loop()
        started = asyncio.Event()
        release = threading.Event()

        def hold(scope: tmux_cxx.NativeRequestScope) -> None:
            """
            Retain the active worker until the cancellation witness explicitly permits retirement.
            """
            loop.call_soon_threadsafe(started.set)
            assert release.wait(0.7)

        async def turn() -> None:
            """Allow cancellation handlers to suspend again without sleeps or native polling."""
            progressed = asyncio.Event()
            loop.call_soon(progressed.set)
            await progressed.wait()

        pending = asyncio.create_task(scheduler.submit("session.observe", hold))
        try:
            await started.wait()
            pending.cancel("first-request")
            await turn()
            assert not pending.done()
            pending.cancel("second-request")
            await turn()
            assert not pending.done()
            closer = asyncio.create_task(scheduler.aclose())
            await turn()
            closer.cancel("first-close")
            await turn()
            assert not closer.done()
            closer.cancel("second-close")
            await turn()
            assert not closer.done()
            release.set()
            with pytest.raises(tmux_cxx.RequestCancelledError) as cancelled:
                await pending
            assert cancelled.value.args == ("first-request",)
            assert cancelled.value.operation == "session.observe"
            assert cancelled.value.effects == tmux_cxx.NativeRequestEffects.NONE
            assert pending.cancelling() == 2
            with pytest.raises(asyncio.CancelledError) as closed:
                await closer
            assert closed.value.args == ("first-close",)
            assert closer.cancelling() == 2
            await scheduler.aclose()
        finally:
            release.set()
            await scheduler.aclose()

    asyncio.run(exercise())


def test_async_admission_preserves_context_and_reuses_retired_capacity() -> None:
    """Bounded admission rejects excess work while reused workers receive each request's context."""
    from tmux_cxx.async_request_scheduler import AsyncRequestScheduler

    async def exercise() -> None:
        """
        Hold one admitted request, reject excess work, and reuse its worker with a new context.
        """
        scheduler = AsyncRequestScheduler(None, max_pending=1, request_workers=1)
        context = ContextVar("async_request_context", default="unset")
        loop = asyncio.get_running_loop()
        started = asyncio.Event()
        release = threading.Event()
        observed: list[tuple[str, int]] = []

        def hold(scope: tmux_cxx.NativeRequestScope) -> tuple[str, int]:
            """
            Capture the first request context and hold its admission until explicitly released.
            """
            value = (context.get(), threading.get_ident())
            loop.call_soon_threadsafe(started.set)
            assert release.wait(0.7)
            return value

        def observe(scope: tmux_cxx.NativeRequestScope) -> tuple[str, int]:
            """Record the current request context on the reused ordinary worker."""
            value = (context.get(), threading.get_ident())
            observed.append(value)
            return value

        context.set("first")
        pending = asyncio.create_task(scheduler.submit("session.observe", hold))
        try:
            await started.wait()
            context.set("rejected")
            with pytest.raises(tmux_cxx.TmuxError) as rejected:
                await scheduler.submit("session.observe", observe)
            assert rejected.value.code == "backpressure"
            assert rejected.value.effects == tmux_cxx.NativeRequestEffects.NONE
            assert not observed
            release.set()
            first = await pending
            assert first[0] == "first" and context.get() == "rejected"
            context.set("second")
            second = await scheduler.submit("session.observe", observe)
            assert second == ("second", first[1])
            assert observed == [second] and context.get() == "second"
        finally:
            release.set()
            await scheduler.aclose()

    asyncio.run(exercise())
