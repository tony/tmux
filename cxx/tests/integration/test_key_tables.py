"""Exercise runtime key definitions through synchronous and asynchronous native bindings."""

from __future__ import annotations

import asyncio

import pytest
import tmux_cxx


def test_key_definitions_preserve_copied_bodies(server: str) -> None:
    """Inspect canonical commands, reject partial replacement, and preserve independent copies."""
    with tmux_cxx.ServerConnection(server) as connection:
        connection.bind_key("python-keys", "x", "setb -b selected 'two words'", "key note")
        copied = next(
            table for table in connection.key_tables().tables if table.name == "python-keys"
        )
        assert copied.bindings[0].key == "x"
        assert copied.bindings[0].note == "key note"
        assert copied.bindings[0].commands[0].name == "set-buffer"
        assert copied.bindings[0].commands[0].arguments == [b"-b", b"selected", b"two words"]
        with pytest.raises(tmux_cxx.TmuxError) as invalid:
            connection.bind_key("python-keys", "x", "set-buffer changed; missing-command")
        assert invalid.value.code == "invalid_argument"
        unchanged = next(
            table for table in connection.key_tables().tables if table.name == "python-keys"
        )
        assert (
            unchanged.bindings[0].commands[0].arguments == copied.bindings[0].commands[0].arguments
        )
        connection.bind_key("python-keys", "x", "set-buffer -b selected changed")
        connection.bind_key("python-keys", "y", "set-buffer -b selected second", "")
        replaced = next(
            table for table in connection.key_tables().tables if table.name == "python-keys"
        )
        assert [binding.key for binding in replaced.bindings] == ["x", "y"]
        assert replaced.bindings[0].note is None
        assert replaced.bindings[1].note == ""
        assert copied.bindings[0].commands[0].arguments[-1] == b"two words"
        with pytest.raises(tmux_cxx.TmuxError) as stale:
            connection.select_client_key_table(99999, "python-keys")
        assert stale.value.code == "not_found"
        assert connection.unbind_key("python-keys", "x")
        assert not connection.unbind_key("python-keys", "x")
        assert connection.remove_key_table("python-keys")
        assert not connection.remove_key_table("python-keys")


def test_async_key_definitions_share_native_state(server: str) -> None:
    """Await all key-table operations without introducing a separate Python definition store."""

    async def exercise() -> None:
        """Observe asynchronous assignments from an independent native connection."""
        async with tmux_cxx.AsyncServerConnection(server) as connection:
            await connection.bind_key(
                "async-keys", "a", "set-buffer -b selected async", "async note"
            )
            with tmux_cxx.ServerConnection(server) as observer:
                owner = observer.key_tables().server_instance
                copied = next(
                    table for table in observer.key_tables().tables if table.name == "async-keys"
                )
            snapshot = await connection.key_tables()
            assert snapshot.server_instance == owner
            assert copied.bindings[0].note == "async note"
            with pytest.raises(tmux_cxx.TmuxError) as stale:
                await connection.select_client_key_table(99999, "async-keys")
            assert stale.value.code == "not_found"
            await connection.bind_key("async-keys", "b", "set-buffer -b selected next")
            assert await connection.unbind_key("async-keys", "a")
            assert await connection.remove_key_table("async-keys")
            assert not await connection.remove_key_table("async-keys")

    asyncio.run(exercise())
