"""Prove asynchronous cancellation and conservative effects through owned native sockets."""

from __future__ import annotations

import asyncio
import socket
import struct
import threading
from collections.abc import Iterator
from concurrent.futures import ThreadPoolExecutor

import pytest
import tmux_cxx

from tests.compat.test_native_replies import native_bytes, read_native_frame

OWNER = b"2" * 32


@pytest.fixture
def native_peer(tmp_path_factory: pytest.TempPathFactory) -> Iterator[tuple[str, socket.socket]]:
    """Own a short native endpoint whose blocking peer operations have subsecond watchdogs."""
    endpoint = str(tmp_path_factory.mktemp("async_peer") / "sock")
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as listener:
        listener.settimeout(0.7)
        listener.bind(endpoint + ".native")
        listener.listen(8)
        yield endpoint, listener


def session_catalog() -> bytes:
    """Advertise only the query and mutation identities exercised by controlled native peers."""
    descriptions = (
        struct.pack("<H", 2)
        + native_bytes(b"session.list")
        + struct.pack("<HQ", 0, 1)
        + struct.pack("<H", 3)
        + native_bytes(b"session.rename")
        + struct.pack("<HQ", 1, 2)
    )
    return struct.pack("<HIQI", 1, 1048576, 3, 2) + descriptions


def send_reply(peer: socket.socket, operation: int, result: bytes) -> None:
    """Return a version-one success envelope without extending its established wire shape."""
    envelope = native_bytes(OWNER) + struct.pack("<HI", 0, 0) + result
    peer.sendall(struct.pack("<4sHHI", b"TMXD", 1, operation, len(envelope)) + envelope)


def accept_frame(listener: socket.socket) -> tuple[socket.socket, int, bytes]:
    """Accept one owned connection and retain its socket only after receiving a complete frame."""
    peer = listener.accept()[0]
    peer.settimeout(0.7)
    try:
        operation, arguments = read_native_frame(peer)
        return peer, operation, arguments
    except BaseException:
        peer.close()
        raise


def answer_initial_query(listener: socket.socket, traffic: list[int]) -> None:
    """Warm the shared catalog and complete its first empty session query."""
    for expected, result in ((0, session_catalog()), (2, struct.pack("<I", 0))):
        peer, operation, arguments = accept_frame(listener)
        with peer:
            owner = b"" if expected == 0 else OWNER
            expected_arguments = native_bytes(owner)
            if expected == 0:
                expected_arguments += struct.pack("<H", 1)
            assert (operation, arguments) == (expected, expected_arguments)
            traffic.append(operation)
            send_reply(peer, operation, result)


async def drain_requests(
    connection: tmux_cxx.AsyncServerConnection, *pending: asyncio.Task[object] | None
) -> None:
    """Cancel this test's outstanding operations and require bounded connection drainage."""
    owned = [request for request in pending if request is not None]
    for request in owned:
        request.cancel()
    await asyncio.wait_for(asyncio.gather(*owned, return_exceptions=True), 0.7)
    await asyncio.wait_for(connection.aclose(), 0.7)


def test_cancelled_handshake_owner_releases_sibling_negotiation(
    native_peer: tuple[str, socket.socket],
) -> None:
    """Cancel a withheld handshake while a sibling renegotiates and finishes its query."""
    assert hasattr(tmux_cxx, "AsyncServerConnection"), "missing typed AsyncServerConnection"
    endpoint, listener = native_peer
    traffic: list[int] = []
    with ThreadPoolExecutor(max_workers=1) as worker:

        async def exercise() -> None:
            """Retain independent cancellation while sharing the negotiated native catalog."""
            loop = asyncio.get_running_loop()
            admitted = asyncio.Event()
            release_sibling = threading.Event()

            def respond() -> None:
                """Require handshake closure before accepting the sibling's new attempt."""
                peer, operation, arguments = accept_frame(listener)
                with peer:
                    assert (operation, arguments) == (0, native_bytes(b"") + struct.pack("<H", 1))
                    traffic.append(operation)
                    loop.call_soon_threadsafe(admitted.set)
                    assert peer.recv(1) == b"", "cancelled negotiation retained its socket"
                peer, operation, arguments = accept_frame(listener)
                with peer:
                    assert (operation, arguments) == (0, native_bytes(b"") + struct.pack("<H", 1))
                    traffic.append(operation)
                    assert release_sibling.wait(0.7), "cancelled owner did not finish draining"
                    send_reply(peer, operation, session_catalog())
                peer, operation, arguments = accept_frame(listener)
                with peer:
                    assert (operation, arguments) == (2, native_bytes(OWNER))
                    traffic.append(operation)
                    send_reply(peer, operation, struct.pack("<I", 0))

            response = worker.submit(respond)
            connection = tmux_cxx.AsyncServerConnection(endpoint)
            owner = asyncio.create_task(connection.sessions())
            sibling: asyncio.Task[object] | None = None
            try:
                await asyncio.wait_for(admitted.wait(), 0.7)
                sibling = asyncio.create_task(connection.sessions())
                responsive = asyncio.Event()
                loop.call_soon(responsive.set)
                await asyncio.wait_for(responsive.wait(), 0.7)
                assert not owner.done() and not sibling.done()
                owner.cancel("cancel handshake owner")
                with pytest.raises(tmux_cxx.RequestCancelledError) as cancelled:
                    await asyncio.wait_for(owner, 0.7)
                assert cancelled.value.args == ("cancel handshake owner",)
                assert cancelled.value.operation == "session.list"
                assert cancelled.value.server_instance == ""
                assert cancelled.value.effects == tmux_cxx.NativeRequestEffects.NONE
                release_sibling.set()
                assert await asyncio.wait_for(sibling, 0.7) == []
                await asyncio.wait_for(asyncio.wrap_future(response), 0.7)
                assert traffic == [0, 0, 2]
            finally:
                release_sibling.set()
                await drain_requests(connection, owner, sibling)

        asyncio.run(exercise())


def test_admitted_query_cancellation_and_timeout_preserve_sibling_progress(
    native_peer: tuple[str, socket.socket],
) -> None:
    """Interrupt complete query frames while preserving siblings and accurate effect context."""
    endpoint, listener = native_peer
    traffic: list[int] = []
    with ThreadPoolExecutor(max_workers=1) as worker:

        async def exercise() -> None:
            """Observe socket closure for running cancellation and a receive deadline."""
            loop = asyncio.get_running_loop()
            admitted = [asyncio.Event(), asyncio.Event()]

            def respond() -> None:
                """Alternate withheld queries and successful siblings using the shared catalog."""
                answer_initial_query(listener, traffic)
                for index in range(2):
                    peer, operation, arguments = accept_frame(listener)
                    with peer:
                        assert (operation, arguments) == (2, native_bytes(OWNER))
                        traffic.append(operation)
                        loop.call_soon_threadsafe(admitted[index].set)
                        assert peer.recv(1) == b"", "interrupted query retained its socket"
                    peer, operation, arguments = accept_frame(listener)
                    with peer:
                        assert (operation, arguments) == (2, native_bytes(OWNER))
                        traffic.append(operation)
                        send_reply(peer, operation, struct.pack("<I", 0))

            response = worker.submit(respond)
            connection = tmux_cxx.AsyncServerConnection(endpoint, timeout_ms=150)
            pending: asyncio.Task[object] | None = None
            try:
                assert await connection.sessions() == []
                pending = asyncio.create_task(connection.sessions())
                await asyncio.wait_for(admitted[0].wait(), 0.7)
                pending.cancel()
                with pytest.raises(tmux_cxx.RequestCancelledError) as cancelled:
                    await asyncio.wait_for(pending, 0.7)
                assert cancelled.value.operation == "session.list"
                assert cancelled.value.server_instance == OWNER.decode()
                assert cancelled.value.effects == tmux_cxx.NativeRequestEffects.NONE
                assert await connection.sessions() == []
                pending = asyncio.create_task(connection.sessions())
                await asyncio.wait_for(admitted[1].wait(), 0.7)
                with pytest.raises(tmux_cxx.TmuxError) as expired:
                    await asyncio.wait_for(pending, 0.7)
                assert expired.value.code == "timeout"
                assert expired.value.operation == "session.list"
                assert expired.value.server_instance == OWNER.decode()
                assert expired.value.effects == tmux_cxx.NativeRequestEffects.NONE
                assert await connection.sessions() == []
                await asyncio.wait_for(asyncio.wrap_future(response), 0.7)
                assert traffic == [0, 2, 2, 2, 2, 2]
            finally:
                await drain_requests(connection, pending)

        asyncio.run(exercise())


def test_queued_cancellation_sends_no_mutation_and_queue_time_counts(
    native_peer: tuple[str, socket.socket],
) -> None:
    """Cancel a queued mutation and charge queued query time against its original deadline."""
    endpoint, listener = native_peer
    traffic: list[int] = []
    with ThreadPoolExecutor(max_workers=1) as worker:

        async def exercise() -> None:
            """Prove worker occupancy from a complete frame before queue admission."""
            loop = asyncio.get_running_loop()
            admitted = asyncio.Event()

            def respond() -> None:
                """Retain the occupying query until its native deadline closes the owned socket."""
                answer_initial_query(listener, traffic)
                peer, operation, arguments = accept_frame(listener)
                with peer:
                    assert (operation, arguments) == (2, native_bytes(OWNER))
                    traffic.append(operation)
                    loop.call_soon_threadsafe(admitted.set)
                    assert peer.recv(1) == b"", "expired occupying request retained its socket"

            response = worker.submit(respond)
            connection = tmux_cxx.AsyncServerConnection(endpoint, timeout_ms=200, request_workers=1)
            occupying: asyncio.Task[object] | None = None
            mutation: asyncio.Task[object] | None = None
            queued: asyncio.Task[object] | None = None
            try:
                assert await connection.sessions() == []
                occupying = asyncio.create_task(connection.sessions())
                await asyncio.wait_for(admitted.wait(), 0.7)
                mutation = asyncio.create_task(connection.rename_session(1, "must-not-send"))
                submitted_at = loop.time()
                queued = asyncio.create_task(connection.sessions())
                scheduled = asyncio.Event()
                loop.call_soon(scheduled.set)
                await asyncio.wait_for(scheduled.wait(), 0.7)
                assert not mutation.done() and not queued.done()
                mutation.cancel()
                with pytest.raises(tmux_cxx.RequestCancelledError) as cancelled:
                    await asyncio.wait_for(mutation, 0.7)
                assert cancelled.value.operation == "session.rename"
                assert cancelled.value.server_instance == OWNER.decode()
                assert cancelled.value.effects == tmux_cxx.NativeRequestEffects.NONE
                failures = await asyncio.wait_for(
                    asyncio.gather(occupying, queued, return_exceptions=True), 0.7
                )
                assert loop.time() - submitted_at < 0.32, (
                    "queue wait granted a fresh request budget"
                )
                for failure in failures:
                    assert isinstance(failure, tmux_cxx.TmuxError)
                    assert failure.code == "timeout" and failure.operation == "session.list"
                    assert failure.server_instance == OWNER.decode()
                    assert failure.effects == tmux_cxx.NativeRequestEffects.NONE
                await asyncio.wait_for(asyncio.wrap_future(response), 0.7)
            finally:
                await drain_requests(connection, occupying, mutation, queued)

        asyncio.run(exercise())
    listener.setblocking(False)
    while True:
        try:
            peer = listener.accept()[0]
        except BlockingIOError:
            break
        with peer:
            peer.settimeout(0.7)
            if peer.recv(1, socket.MSG_PEEK) == b"":
                continue
            operation, arguments = read_native_frame(peer)
            assert (operation, arguments) == (2, native_bytes(OWNER))
            traffic.append(operation)
    assert traffic in ([0, 2, 2], [0, 2, 2, 2])


def test_cancelled_lost_mutation_reply_reports_possible_effects_without_retry(
    server: str, native_peer: tuple[str, socket.socket]
) -> None:
    """Withhold a committed mutation's reply and retain effect uncertainty without a retry."""
    endpoint, listener = native_peer
    forwarded: list[int] = []
    with tmux_cxx.ServerConnection(server) as observer:
        session = observer.create_session("before-lost-reply", "/bin/cat")
        baseline = observer.observe_sessions().next_event
        owner = baseline.server_instance.encode()
        with ThreadPoolExecutor(max_workers=1) as worker:

            async def exercise() -> None:
                """Confirm the mutation independently before cancelling its pending reply."""
                loop = asyncio.get_running_loop()
                committed = asyncio.Event()

                def forward() -> None:
                    """Forward daemon frames and require cancellation to close the reply socket."""
                    for expected in (0, 3):
                        peer, operation, arguments = accept_frame(listener)
                        with peer, socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as backend:
                            assert operation == expected
                            if operation == 3:
                                assert arguments == (
                                    native_bytes(owner)
                                    + struct.pack("<Q", session.id)
                                    + native_bytes(b"committed-lost-reply")
                                )
                            backend.settimeout(0.7)
                            backend.connect(server + ".native")
                            backend.sendall(
                                struct.pack("<4sHHI", b"TMXD", 1, operation, len(arguments))
                                + arguments
                            )
                            forwarded.append(operation)
                            selected, reply = read_native_frame(backend)
                            assert selected == operation
                            assert reply.startswith(native_bytes(owner) + struct.pack("<HI", 0, 0))
                            if operation == 0:
                                peer.sendall(
                                    struct.pack("<4sHHI", b"TMXD", 1, operation, len(reply)) + reply
                                )
                            else:
                                loop.call_soon_threadsafe(committed.set)
                                assert peer.recv(1) == b"", "cancelled mutation retained its socket"

                response = worker.submit(forward)
                connection = tmux_cxx.AsyncServerConnection(endpoint)
                pending = asyncio.create_task(
                    connection.rename_session(session.id, "committed-lost-reply")
                )
                try:
                    await asyncio.wait_for(committed.wait(), 0.7)
                    assert observer.sessions()[0].name == "committed-lost-reply"
                    changes = observer.read_session_events(baseline)
                    assert len(changes.records) == 1
                    assert isinstance(changes.records[0].event, tmux_cxx.SessionRenamedEvent)
                    assert changes.records[0].event.name == "committed-lost-reply"
                    pending.cancel()
                    with pytest.raises(tmux_cxx.RequestCancelledError) as cancelled:
                        await asyncio.wait_for(pending, 0.7)
                    assert cancelled.value.operation == "session.rename"
                    assert cancelled.value.server_instance == owner.decode()
                    assert cancelled.value.effects == tmux_cxx.NativeRequestEffects.POSSIBLE
                    await asyncio.wait_for(asyncio.wrap_future(response), 0.7)
                finally:
                    await drain_requests(connection, pending)

            asyncio.run(exercise())
        assert forwarded == [0, 3]
        listener.setblocking(False)
        with pytest.raises(BlockingIOError):
            listener.accept()
        assert observer.sessions()[0].name == "committed-lost-reply"
        assert (
            observer.read_session_events(baseline).next_cursor.next_sequence
            == baseline.next_sequence + 1
        )
