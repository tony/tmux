"""Exercise typed hook ownership and committed hook effects through the native extension."""

from __future__ import annotations

import asyncio

import pytest
import tmux_cxx


def test_hook_assignments_and_inherited_execution(server: str) -> None:
    """Preserve empty assignments and rejected updates, then observe inherited hook execution."""
    with tmux_cxx.ServerConnection(server) as connection:
        session = connection.create_session("hooks", "/bin/cat")
        owner = tmux_cxx.SessionHooks(session.id)
        global_owner = tmux_cxx.GlobalSessionHooks()
        connection.set_hook(
            global_owner,
            "session-renamed",
            "set-buffer -b hook-result 'two words'; wait-for -S hook-done",
        )
        inherited = connection.hooks(owner)
        assert isinstance(inherited.owner, tmux_cxx.SessionHooks)
        assert inherited.owner.session == session.id
        assert all(hook.scope == tmux_cxx.HookScope.SESSION for hook in inherited.hooks)
        assert all(hook.members is None for hook in inherited.hooks)
        connection.set_hook(owner, "session-renamed", None)
        assert connection.hooks(owner).hooks[2].members == []
        connection.set_hook(owner, "session-renamed", "")
        members = connection.hooks(owner).hooks[2].members
        assert members is not None and len(members) == 1 and members[0].commands == []
        assert connection.append_hook(owner, "session-renamed", "") == 1
        connection.set_hook_member(owner, "session-renamed", 7, "setb -b local 'exact argument'")
        copied = connection.hooks(owner).hooks[2].members
        assert copied is not None and [member.index for member in copied] == [0, 1, 7]
        assert copied[2].commands[0].name == "set-buffer"
        assert copied[2].commands[0].arguments == [b"-b", b"local", b"exact argument"]
        with pytest.raises(tmux_cxx.TmuxError) as invalid:
            connection.set_hook(owner, "session-renamed", "set-buffer x; missing-command")
        assert invalid.value.code == "invalid_argument"
        unchanged = connection.hooks(owner).hooks[2].members
        assert unchanged is not None
        assert unchanged[2].commands[0].arguments == copied[2].commands[0].arguments
        assert connection.remove_hook_member(owner, "session-renamed", 7)
        assert not connection.remove_hook_member(owner, "session-renamed", 7)
        assert connection.unset_hook(owner, "session-renamed")
        assert not connection.unset_hook(owner, "session-renamed")
        connection.rename_session(session.id, "hook-fired")
        connection.wait_for_signal("hook-done", 500)
        assert connection.read_paste_buffer("hook-result") == b"two words"
        assert copied[2].commands[0].arguments[-1] == b"exact argument"
        for other in (
            tmux_cxx.GlobalWindowHooks(),
            tmux_cxx.WindowHooks(session.window),
            tmux_cxx.PaneHooks(session.pane),
        ):
            assert connection.hooks(other).server_instance == inherited.server_instance
            with pytest.raises(tmux_cxx.TmuxError) as wrong_scope:
                connection.set_hook(other, "session-renamed", "")
            assert wrong_scope.value.code == "invalid_argument"
        connection.kill_session(session.id)
        with pytest.raises(tmux_cxx.TmuxError) as stale:
            connection.hooks(owner)
        assert stale.value.code == "not_found"


def test_async_hook_operations_share_native_state(server: str) -> None:
    """Await native hook assignment and inspection through the bounded asyncio scheduler."""

    async def exercise() -> None:
        """Retire the asynchronous connection after observing its hook's completion signal."""
        async with tmux_cxx.AsyncServerConnection(server) as connection:
            session = await connection.create_session("async-hooks", "/bin/cat")
            owner = tmux_cxx.SessionHooks(session.id)
            await connection.set_hook(owner, "session-renamed", "wait-for -S async-hook-done")
            await connection.rename_session(session.id, "async-hook-fired")
            await connection.wait_for_signal("async-hook-done", 500)
            snapshot = await connection.hooks(owner)
            assert isinstance(snapshot.owner, tmux_cxx.SessionHooks)
            assert snapshot.owner.session == session.id
            assert await connection.unset_hook(owner, "session-renamed")

    asyncio.run(exercise())
