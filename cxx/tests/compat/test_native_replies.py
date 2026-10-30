"""Reject untrusted native reply metadata through the compiled C++ connection."""

import socket
import struct
from concurrent.futures import ThreadPoolExecutor

import pytest
import tmux_cxx


def native_bytes(value: bytes) -> bytes:
    """Encode counted native bytes without changing Unicode or binary content."""
    return struct.pack("<I", len(value)) + value


def paste_buffer_metadata(name: bytes, automatic: int, revision: int, count: int = 5) -> bytes:
    """Encode copied metadata for controlled native-reply corruption cases."""
    return native_bytes(name) + struct.pack("<IHQ", count, automatic, revision)


def window_options_metadata(
    owner: bytes, window: int | None = 1, mode_keys: int = 0, revision: int = 1
) -> bytes:
    """Encode owner-qualified options for controlled target and enum corruption."""
    target = struct.pack("<H", window is not None)
    if window is not None:
        target += struct.pack("<Q", window)
    return native_bytes(owner) + target + struct.pack("<IQ", mode_keys, revision)


def hook_table_metadata(owner: bytes = b"2" * 32, target: int = 1, scope: int = 0) -> bytes:
    """Encode one session-owned declaration for controlled identity and scope corruption."""
    return (
        native_bytes(owner)
        + struct.pack("<HQI", 2, target, 1)
        + native_bytes(b"session-renamed")
        + struct.pack("<HH", scope, 0)
    )


def startup_configuration_metadata(
    owner: bytes = b"2" * 32, phase: int = 3, truncated: int = 0, causes: tuple[bytes, ...] = ()
) -> bytes:
    """Encode startup metadata for controlled owner, phase, and diagnostic corruption."""
    return (
        native_bytes(owner)
        + struct.pack("<HI", phase, len(causes))
        + b"".join(native_bytes(cause) for cause in causes)
        + struct.pack("<H", truncated)
    )


def window_zoom_metadata(
    owner: bytes = b"2" * 32,
    window: int = 1,
    pane: int | None = None,
    revision: int = 1,
) -> bytes:
    """Encode a zoom snapshot for controlled owner, target, and presence corruption."""
    target = struct.pack("<QH", window, pane is not None)
    if pane is not None:
        target += struct.pack("<Q", pane)
    return native_bytes(owner) + target + struct.pack("<Q", revision)


def window_layout_metadata(
    layout: bytes = b"b25e,80x24,0,0,1",
    visible: bytes = b"b25e,80x24,0,0,1",
) -> bytes:
    """Encode valid owner and target metadata around controlled layout-text corruption."""
    return (
        native_bytes(b"2" * 32)
        + struct.pack("<Q", 1)
        + native_bytes(layout)
        + native_bytes(visible)
        + struct.pack("<Q", 1)
    )


def copy_mode_metadata(
    *,
    owner: bytes = b"2" * 32,
    pane: int = 1,
    dimensions: tuple[int, int, int, int] = (1, 3, 1, 0),
    cursor: tuple[int, int] = (0, 0),
    source: bytes | None = None,
    keys: tuple[int, int] = (0, 0),
    selection: bytes = b"\0\0",
    line: bytes = b"abc",
) -> bytes:
    """Encode bounded frozen state for controlled ownership, coordinate, and enum corruption."""
    return (
        native_bytes(owner)
        + struct.pack("<QQH", pane, 1, 1)
        + struct.pack("<6I", *dimensions, *cursor)
        + (struct.pack("<HQI3H", 0, 0, 0, 0, 1, 0) if source is None else source)
        + struct.pack("<2I", *keys)
        + selection
        + native_bytes(line)
    )


def read_native_frame(peer: socket.socket) -> tuple[int, bytes]:
    """Receive one complete bounded frame under the socket's declared timeout."""
    request = bytearray()
    total = 12
    operation = -1
    while len(request) < total:
        fragment = peer.recv(total - len(request))
        assert fragment, "native peer truncated its frame"
        request.extend(fragment)
        if len(request) == 12:
            magic, version, operation, length = struct.unpack("<4sHHI", request)
            assert (magic, version) == (b"TMXD", 2)
            assert length <= 1048576
            total += length
    return operation, bytes(request[12:])


@pytest.mark.parametrize(("operation", "identity"), [(20, "pane.select"), (18, "pane.split")])
def test_optional_zoom_flags_reject_peers_without_capability(
    tmp_path_factory: pytest.TempPathFactory, operation: int, identity: str
) -> None:
    """Optional zoom flags reject older native catalogs before any mutation frame is sent."""
    endpoint = tmp_path_factory.mktemp("native_feature") / "sock"
    owner = b"2" * 32
    capability = 512
    description = struct.pack("<H", operation) + native_bytes(identity.encode())
    description += struct.pack("<HQ", 1, capability)
    handshake = struct.pack("<HIQI", 2, 1048576, capability, 1) + description
    envelope = native_bytes(owner) + struct.pack("<HI", 0, 0) + handshake
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as listener:
        listener.settimeout(0.7)
        listener.bind(str(endpoint) + ".native")
        listener.listen(1)

        def respond() -> None:
            """Advertise baseline operation metadata through a real native socket."""
            with listener.accept()[0] as peer:
                peer.settimeout(0.7)
                selected, request = read_native_frame(peer)
                assert (selected, request) == (0, native_bytes(b"") + struct.pack("<H", 2))
                peer.sendall(struct.pack("<4sHHI", b"TMXD", 2, 0, len(envelope)) + envelope)

        with ThreadPoolExecutor(max_workers=1) as worker:
            response = worker.submit(respond)
            with tmux_cxx.ServerConnection(str(endpoint)) as connection:
                with pytest.raises(tmux_cxx.TmuxError) as rejected:
                    if operation == 20:
                        connection.select_pane(1, preserve_zoom=True)
                    else:
                        connection.split_pane(
                            1,
                            tmux_cxx.PaneSplitOrientation.LEFT_RIGHT,
                            "/bin/cat",
                            zoom_new_pane=True,
                        )
                assert rejected.value.code == "unsupported"
                assert rejected.value.operation == identity
                assert rejected.value.server_instance == owner.decode()
            response.result(timeout=0.7)
        listener.setblocking(False)
        with pytest.raises(BlockingIOError):
            listener.accept()


def test_native_invalid_name_rejected_before_effects(server: str) -> None:
    """Raw native create and rename requests reject invalid text without changing server state."""

    def request(operation: int, arguments: bytes) -> bytes:
        """Exchange an owned daemon request and require its corresponding reply."""
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as peer:
            peer.settimeout(0.7)
            peer.connect(server + ".native")
            peer.sendall(struct.pack("<4sHHI", b"TMXD", 2, operation, len(arguments)) + arguments)
            selected, reply = read_native_frame(peer)
            assert selected == operation
            return reply

    negotiated = request(0, native_bytes(b"") + struct.pack("<H", 2))
    length = struct.unpack_from("<I", negotiated)[0]
    owner = negotiated[4 : 4 + length]
    assert length == 32
    assert struct.unpack_from("<H", negotiated, 4 + length)[0] == 0
    created = request(1, native_bytes(owner) + native_bytes(b"\xff") + native_bytes(b"/bin/cat"))
    assert struct.unpack_from("<H", created, 4 + length)[0] == 3
    with tmux_cxx.ServerConnection(server) as connection:
        assert connection.sessions() == []
        session = connection.create_session("valid", "/bin/cat")
        assert session.id == 1
        renamed = request(
            3, native_bytes(owner) + struct.pack("<Q", session.id) + native_bytes(b"\xff")
        )
        assert struct.unpack_from("<H", renamed, 4 + length)[0] == 3
        unchanged = connection.sessions()[0]
        assert (unchanged.name, unchanged.revision) == (session.name, session.revision)
        assert connection.window(session.window).name == session.name


@pytest.mark.parametrize(
    ("owner", "code", "message", "suffix"),
    [
        (b"", 11, b"unsupported", b""),
        (b"invalid", 11, b"unsupported", b""),
        (b"0" * 32, 65535, b"unsupported", b""),
        (b"0" * 32, 11, b"unsupported", b"extra"),
        (b"0" * 32, 11, b"\xff", b""),
    ],
    ids=["missing-owner", "invalid-owner", "unknown-error", "excess-error-bytes", "invalid-utf8"],
)
def test_native_reply_rejects_untrusted_envelope(
    tmp_path_factory: pytest.TempPathFactory, owner: bytes, code: int, message: bytes, suffix: bytes
) -> None:
    """Untrusted reply envelopes cannot pin an owner before later valid traffic is admitted."""
    endpoint = tmp_path_factory.mktemp("native_peer") / "sock"
    payload = (
        struct.pack("<I", len(owner))
        + owner
        + struct.pack("<HI", code, len(message))
        + message
        + suffix
    )
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as listener:
        listener.settimeout(0.7)
        listener.bind(str(endpoint) + ".native")
        listener.listen(1)

        def respond(envelope: bytes) -> None:
            """Read a complete handshake before returning this test's selected reply envelope."""
            with listener.accept()[0] as peer:
                peer.settimeout(0.7)
                operation, request = read_native_frame(peer)
                assert (operation, request) == (0, b"\0" * 4 + struct.pack("<H", 2))
                peer.sendall(struct.pack("<4sHHI", b"TMXD", 2, operation, len(envelope)) + envelope)

        with ThreadPoolExecutor(max_workers=1) as worker:
            response = worker.submit(respond, payload)
            with tmux_cxx.ServerConnection(str(endpoint)) as connection:
                with pytest.raises(tmux_cxx.TmuxError) as failure:
                    connection.sessions()
                assert failure.value.code == "protocol"
                assert failure.value.operation == "session.list"
                response.result(timeout=0.7)
                valid_owner = b"1" * 32
                valid_message = b"declared unsupported operation"
                valid = (
                    struct.pack("<I", len(valid_owner))
                    + valid_owner
                    + struct.pack("<HI", 11, len(valid_message))
                    + valid_message
                )
                response = worker.submit(respond, valid)
                with pytest.raises(tmux_cxx.TmuxError) as declared:
                    connection.sessions()
                assert declared.value.code == "unsupported"
                assert declared.value.server_instance == valid_owner.decode()
                response.result(timeout=0.7)


@pytest.mark.parametrize(
    ("operation", "identity", "effect", "capability", "malformed"),
    [
        (
            1,
            "session.create",
            1,
            1,
            struct.pack("<4Q", 1, 2, 3, 4) + native_bytes(b"\xff") + struct.pack("<Q", 1),
        ),
        (2, "session.list", 0, 1, b"\0"),
        (
            2,
            "session.list",
            0,
            1,
            struct.pack("<I4Q", 1, 1, 2, 3, 4) + native_bytes(b"\xff") + struct.pack("<Q", 1),
        ),
        (3, "session.rename", 1, 2, b"extra"),
        (4, "session.kill", 1, 1, b"extra"),
        (5, "pane.send_input", 2, 8, b"extra"),
        (6, "pane.read_output", 0, 16, b"\0"),
        (7, "pane.wait_output", 0, 32, b"\0"),
        (8, "window.link", 1, 4, b"\0"),
        (9, "window.unlink", 1, 4, b"extra"),
        (10, "window.list_links", 0, 4, b"\0"),
        (11, "window.read", 0, 4, b"\0"),
        (
            11,
            "window.read",
            0,
            4,
            struct.pack("<2Q", 1, 2) + native_bytes(b"\xff") + struct.pack("<Q", 1),
        ),
        (
            25,
            "session.observe",
            0,
            2048,
            struct.pack("<I", 0) + native_bytes(b"3" * 32) + struct.pack("<Q", 0),
        ),
        (36, "paste_buffer.add", 1, 1024, struct.pack("<H", 2)),
        (36, "paste_buffer.add", 1, 1024, struct.pack("<H", 0)),
        (
            36,
            "paste_buffer.add",
            1,
            1024,
            struct.pack("<H", 1) + paste_buffer_metadata(b"buffer0", 0, 1),
        ),
        (
            36,
            "paste_buffer.add",
            1,
            1024,
            struct.pack("<H", 1) + paste_buffer_metadata(b"buffer0", 1, 1, 4),
        ),
        (37, "paste_buffer.list", 0, 1024, struct.pack("<I", 101)),
        (
            37,
            "paste_buffer.list",
            0,
            1024,
            struct.pack("<I", 2)
            + paste_buffer_metadata(b"duplicate", 0, 2)
            + paste_buffer_metadata(b"duplicate", 0, 1),
        ),
        (
            37,
            "paste_buffer.list",
            0,
            1024,
            struct.pack("<I", 51)
            + b"".join(
                paste_buffer_metadata(f"buffer{index}".encode(), 1, 51 - index)
                for index in range(51)
            ),
        ),
        (
            37,
            "paste_buffer.list",
            0,
            1024,
            struct.pack("<I", 2)
            + paste_buffer_metadata(b"old", 0, 1)
            + paste_buffer_metadata(b"new", 0, 2),
        ),
        (38, "paste_buffer.paste_top", 2, 1032, b"extra"),
        (39, "window.set_option", 1, 32768, b"extra"),
        (40, "window.options", 0, 32768, native_bytes(b"2" * 32) + struct.pack("<H", 2)),
        (40, "window.options", 0, 32768, window_options_metadata(b"3" * 32)),
        (40, "window.options", 0, 32768, window_options_metadata(b"2" * 32, None)),
        (40, "window.options", 0, 32768, window_options_metadata(b"2" * 32, 0)),
        (40, "window.options", 0, 32768, window_options_metadata(b"2" * 32, 2)),
        (40, "window.options", 0, 32768, window_options_metadata(b"2" * 32, mode_keys=2)),
        (40, "window.options", 0, 32768, window_options_metadata(b"2" * 32, revision=0)),
        (40, "window.options", 0, 32768, window_options_metadata(b"2" * 32) + b"extra"),
        (62, "server.startup_configuration", 0, 524288, startup_configuration_metadata(b"3" * 32)),
        (62, "server.startup_configuration", 0, 524288, startup_configuration_metadata(phase=4)),
        (
            62,
            "server.startup_configuration",
            0,
            524288,
            startup_configuration_metadata(truncated=2),
        ),
        (
            62,
            "server.startup_configuration",
            0,
            524288,
            startup_configuration_metadata() + b"extra",
        ),
        (
            62,
            "server.startup_configuration",
            0,
            524288,
            native_bytes(b"2" * 32) + struct.pack("<HIH", 3, 4294967295, 0),
        ),
        (
            62,
            "server.startup_configuration",
            0,
            524288,
            startup_configuration_metadata(causes=(b"\xff",)),
        ),
        (
            62,
            "server.startup_configuration",
            0,
            524288,
            startup_configuration_metadata(causes=(b"cause\0suffix",)),
        ),
        (
            62,
            "server.startup_configuration",
            0,
            524288,
            startup_configuration_metadata(causes=(b"cause\nsuffix",)),
        ),
        (41, "pane.enter_copy_mode", 1, 65536, b"extra"),
        (42, "pane.move_copy_cursor", 1, 65536, b"extra"),
        (43, "pane.move_copy_cursor_to", 1, 65536, b"extra"),
        (44, "pane.scroll_copy_mode", 1, 65536, b"extra"),
        (45, "pane.begin_copy_selection", 1, 65536, b"extra"),
        (46, "pane.clear_copy_selection", 1, 65536, b"extra"),
        (47, "pane.copy_selection", 1, 65536, struct.pack("<H", 2)),
        (
            47,
            "pane.copy_selection",
            1,
            65536,
            struct.pack("<H", 1) + paste_buffer_metadata(b"named", 0, 1),
        ),
        (48, "pane.cancel_copy_mode", 1, 65536, b"extra"),
        (49, "pane.copy_mode", 0, 65536, native_bytes(b"2" * 32) + struct.pack("<QQH", 1, 1, 2)),
        (49, "pane.copy_mode", 0, 65536, copy_mode_metadata(owner=b"3" * 32)),
        (49, "pane.copy_mode", 0, 65536, copy_mode_metadata(pane=2)),
        (49, "pane.copy_mode", 0, 65536, copy_mode_metadata(dimensions=(1, 513, 1, 0))),
        (49, "pane.copy_mode", 0, 65536, copy_mode_metadata(dimensions=(1, 3, 528897, 0))),
        (49, "pane.copy_mode", 0, 65536, copy_mode_metadata(dimensions=(1, 3, 1, 1))),
        (49, "pane.copy_mode", 0, 65536, copy_mode_metadata(cursor=(0, 4))),
        (
            49,
            "pane.copy_mode",
            0,
            65536,
            copy_mode_metadata(dimensions=(1, 3, 2, 0), cursor=(1, 0)),
        ),
        (
            49,
            "pane.copy_mode",
            0,
            65536,
            copy_mode_metadata(source=struct.pack("<HQI3H", 0, 0, 0, 0, 2, 0)),
        ),
        (49, "pane.copy_mode", 0, 65536, copy_mode_metadata(keys=(2, 0))),
        (49, "pane.copy_mode", 0, 65536, copy_mode_metadata(keys=(0, 2))),
        (49, "pane.copy_mode", 0, 65536, copy_mode_metadata(selection=struct.pack("<H", 2))),
        (
            49,
            "pane.copy_mode",
            0,
            65536,
            copy_mode_metadata(selection=struct.pack("<H4I", 1, 0, 0, 0, 1)),
        ),
        (49, "pane.copy_mode", 0, 65536, copy_mode_metadata(line=b"\xff")),
        (49, "pane.copy_mode", 0, 65536, copy_mode_metadata() + b"extra"),
        (53, "pane.toggle_zoom", 1, 131072, window_zoom_metadata(owner=b"3" * 32)),
        (53, "pane.toggle_zoom", 1, 131072, window_zoom_metadata(pane=2)),
        (54, "window.zoom", 0, 131072, native_bytes(b"2" * 32) + struct.pack("<QH", 1, 2)),
        (54, "window.zoom", 0, 131072, window_zoom_metadata(owner=b"3" * 32)),
        (54, "window.zoom", 0, 131072, window_zoom_metadata(window=0)),
        (54, "window.zoom", 0, 131072, window_zoom_metadata(window=2)),
        (54, "window.zoom", 0, 131072, window_zoom_metadata(pane=0)),
        (54, "window.zoom", 0, 131072, window_zoom_metadata(revision=0)),
        (54, "window.zoom", 0, 131072, window_zoom_metadata()[:-1]),
        (54, "window.zoom", 0, 131072, window_zoom_metadata() + b"extra"),
        (55, "window.layout", 0, 512, window_layout_metadata(layout=b"00b4,xx")),
        (55, "window.layout", 0, 512, window_layout_metadata(visible=b"00b4,xx")),
        (68, "hook.list", 0, 1048576, hook_table_metadata(owner=b"3" * 32)),
        (68, "hook.list", 0, 1048576, hook_table_metadata(target=2)),
        (68, "hook.list", 0, 1048576, hook_table_metadata(scope=256)),
        (68, "hook.list", 0, 1048576, hook_table_metadata() + b"extra"),
        (63, "hook.set", 1, 1048576, b"extra"),
        (64, "hook.append", 1, 1048576, b"x"),
        (64, "hook.append", 1, 1048576, struct.pack("<I", 256)),
        (66, "hook.remove_member", 1, 1048576, struct.pack("<H", 2)),
        (69, "key.bind", 1, 2097152, b"extra"),
        (70, "key.unbind", 1, 2097152, struct.pack("<H", 2)),
        (71, "key_table.remove", 1, 2097152, struct.pack("<H", 2)),
        (72, "key_table.list", 0, 2097152, native_bytes(b"3" * 32) + struct.pack("<I", 0)),
        (
            72,
            "key_table.list",
            0,
            2097152,
            native_bytes(b"2" * 32) + struct.pack("<I", 0) + b"extra",
        ),
        (73, "client.select_key_table", 1, 2097152, b"extra"),
    ],
    ids=[
        "create-invalid-utf8",
        "list-truncated",
        "list-invalid-utf8",
        "rename-excess",
        "kill-excess",
        "send-input-excess",
        "read-output-truncated",
        "wait-output-truncated",
        "link-truncated",
        "unlink-excess",
        "list-links-truncated",
        "window-truncated",
        "window-invalid-utf8",
        "observation-wrong-owner",
        "automatic-invalid-optional",
        "automatic-missing-created-buffer",
        "automatic-named-result",
        "automatic-wrong-byte-count",
        "buffer-list-excess-count",
        "buffer-list-duplicate-names",
        "buffer-list-excess-automatic-count",
        "buffer-list-wrong-revision-order",
        "default-paste-excess",
        "window-option-set-excess",
        "window-options-invalid-optional",
        "window-options-wrong-owner",
        "window-options-missing-target",
        "window-options-zero-target",
        "window-options-wrong-target",
        "window-options-unknown-mode",
        "window-options-zero-window-revision",
        "window-options-excess",
        "startup-wrong-owner",
        "startup-unknown-phase",
        "startup-invalid-truncation",
        "startup-excess",
        "startup-excess-cause-count",
        "startup-invalid-utf8-cause",
        "startup-nul-cause",
        "startup-multiline-cause",
        "copy-enter-excess",
        "copy-move-excess",
        "copy-destination-excess",
        "copy-scroll-excess",
        "copy-begin-excess",
        "copy-clear-excess",
        "copy-buffer-invalid-optional",
        "copy-buffer-named-result",
        "copy-cancel-excess",
        "copy-mode-invalid-optional",
        "copy-mode-wrong-owner",
        "copy-mode-wrong-pane",
        "copy-mode-excess-columns",
        "copy-mode-excess-backing",
        "copy-mode-invalid-viewport",
        "copy-mode-invalid-cursor",
        "copy-mode-cursor-outside-viewport",
        "copy-mode-invalid-source-boolean",
        "copy-mode-unknown-live-keys",
        "copy-mode-unknown-highlight-keys",
        "copy-mode-invalid-selection-optional",
        "copy-mode-selection-end-not-cursor",
        "copy-mode-invalid-utf8",
        "copy-mode-excess",
        "zoom-toggle-wrong-owner",
        "zoom-toggle-wrong-pane",
        "zoom-invalid-presence",
        "zoom-wrong-owner",
        "zoom-zero-window",
        "zoom-wrong-window",
        "zoom-zero-pane",
        "zoom-zero-revision",
        "zoom-truncated",
        "zoom-excess",
        "layout-invalid-cell-grammar",
        "visible-layout-invalid-cell-grammar",
        "hooks-wrong-server",
        "hooks-wrong-owner",
        "hooks-narrowed-scope",
        "hooks-excess",
        "hook-set-excess",
        "hook-append-truncated",
        "hook-append-impossible-index",
        "hook-member-invalid-boolean",
        "key-bind-excess",
        "key-unbind-invalid-boolean",
        "key-table-remove-invalid-boolean",
        "key-tables-wrong-owner",
        "key-tables-excess",
        "client-key-table-excess",
    ],
)
def test_native_success_payload_rejection_retains_context(
    tmp_path_factory: pytest.TempPathFactory,
    operation: int,
    identity: str,
    effect: int,
    capability: int,
    malformed: bytes,
    input_bytes: bytes = b"input",
    window_target: int | None = 1,
) -> None:
    """Reject malformed operation payloads with protocol errors and accepted ownership context."""
    endpoint = tmp_path_factory.mktemp("native_payload") / "sock"
    owner = b"2" * 32
    description = (
        struct.pack("<H", operation)
        + native_bytes(identity.encode())
        + struct.pack("<HQ", effect, capability)
    )
    handshake = struct.pack("<HIQI", 2, 1048576, capability, 1) + description
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as listener:
        listener.settimeout(0.7)
        listener.bind(str(endpoint) + ".native")
        listener.listen(1)

        def respond() -> None:
            """Negotiate the selected operation, then send its malformed successful reply."""
            for selected, payload in ((0, handshake), (operation, malformed)):
                with listener.accept()[0] as peer:
                    peer.settimeout(0.7)
                    received, arguments = read_native_frame(peer)
                    assert received == selected
                    if selected == 0:
                        assert arguments == b"\0" * 4 + struct.pack("<H", 2)
                    else:
                        assert arguments.startswith(native_bytes(owner))
                    envelope = native_bytes(owner) + struct.pack("<HI", 0, 0) + payload
                    peer.sendall(
                        struct.pack("<4sHHI", b"TMXD", 2, selected, len(envelope)) + envelope
                    )

        with ThreadPoolExecutor(max_workers=1) as worker:
            response = worker.submit(respond)
            with tmux_cxx.ServerConnection(str(endpoint)) as connection:
                with pytest.raises(tmux_cxx.TmuxError) as failure:
                    match identity:
                        case "key.bind":
                            connection.bind_key("custom", "a", "set-buffer text")
                        case "key.unbind":
                            connection.unbind_key("custom", "a")
                        case "key_table.remove":
                            connection.remove_key_table("custom")
                        case "key_table.list":
                            connection.key_tables()
                        case "client.select_key_table":
                            connection.select_client_key_table(1, "custom")
                        case "server.startup_configuration":
                            connection.startup_configuration()
                        case "hook.list":
                            connection.hooks(tmux_cxx.SessionHooks(1))
                        case "hook.set":
                            connection.set_hook(tmux_cxx.SessionHooks(1), "session-renamed", None)
                        case "hook.append":
                            connection.append_hook(tmux_cxx.SessionHooks(1), "session-renamed", "")
                        case "hook.remove_member":
                            connection.remove_hook_member(
                                tmux_cxx.SessionHooks(1), "session-renamed", 0
                            )
                        case "session.create":
                            connection.create_session("name", "/bin/cat")
                        case "session.list":
                            connection.sessions()
                        case "session.rename":
                            connection.rename_session(1, "name")
                        case "session.kill":
                            connection.kill_session(1)
                        case "pane.send_input":
                            connection.send_pane_input(1, b"input")
                        case "pane.read_output":
                            connection.read_pane_output(1)
                        case "pane.wait_output":
                            connection.wait_pane_output(1, b"needle", 500)
                        case "window.link":
                            connection.link_window(1, 2, 0)
                        case "window.unlink":
                            connection.unlink_window(1)
                        case "window.list_links":
                            connection.window_links(1)
                        case "window.read":
                            connection.window(1)
                        case "session.observe":
                            connection.observe_sessions()
                        case "paste_buffer.add":
                            connection.add_paste_buffer(input_bytes)
                        case "paste_buffer.list":
                            connection.paste_buffers()
                        case "paste_buffer.paste_top":
                            connection.paste_top_buffer(1)
                        case "window.set_option":
                            connection.set_window_option(window_target, "mode-keys", "vi")
                        case "window.options":
                            connection.window_options(window_target)
                        case "pane.enter_copy_mode":
                            connection.enter_copy_mode(1)
                        case "pane.move_copy_cursor":
                            connection.move_copy_cursor(1, tmux_cxx.CopyCursorDirection.RIGHT)
                        case "pane.move_copy_cursor_to":
                            connection.move_copy_cursor_to(
                                1, tmux_cxx.CopyCursorDestination.LINE_START
                            )
                        case "pane.scroll_copy_mode":
                            connection.scroll_copy_mode(1, tmux_cxx.CopyScrollMotion.LINE_UP)
                        case "pane.begin_copy_selection":
                            connection.begin_copy_selection(1)
                        case "pane.clear_copy_selection":
                            connection.clear_copy_selection(1)
                        case "pane.copy_selection":
                            connection.copy_selection(1)
                        case "pane.cancel_copy_mode":
                            connection.cancel_copy_mode(1)
                        case "pane.copy_mode":
                            connection.copy_mode(1)
                        case "pane.toggle_zoom":
                            connection.toggle_pane_zoom(1)
                        case "window.zoom":
                            connection.window_zoom(1)
                        case "window.layout":
                            connection.window_layout(1)
                        case _:
                            raise AssertionError("unknown controlled operation fixture")
                assert failure.value.code == "protocol"
                assert failure.value.operation == identity
                assert failure.value.server_instance == owner.decode()
                if identity == "window.layout":
                    assert "invalid window layout" in str(failure.value)
            response.result(timeout=0.7)


def test_native_empty_automatic_input_rejects_created_metadata(
    tmp_path_factory: pytest.TempPathFactory,
) -> None:
    """An empty automatic request cannot expose a peer's claimed buffer creation."""
    test_native_success_payload_rejection_retains_context(
        tmp_path_factory,
        36,
        "paste_buffer.add",
        1,
        1024,
        struct.pack("<H", 1) + paste_buffer_metadata(b"buffer0", 1, 1),
        input_bytes=b"",
    )


def test_native_global_window_options_reject_window_target(
    tmp_path_factory: pytest.TempPathFactory,
) -> None:
    """A global options observation cannot accept metadata for one window."""
    test_native_success_payload_rejection_retains_context(
        tmp_path_factory,
        40,
        "window.options",
        0,
        32768,
        window_options_metadata(b"2" * 32),
        window_target=None,
    )


@pytest.mark.parametrize(
    "source",
    [
        struct.pack("<HQI3H", 0, 2**63 + 17, 0, 0, 1, 0),
        struct.pack("<HQ2H", 1, 2**63 + 17, 1, 1),
    ],
    ids=["program-history", "command-output"],
)
def test_copy_mode_source_values_remain_typed_and_exact(
    tmp_path_factory: pytest.TempPathFactory, source: bytes
) -> None:
    """Decode both native source alternatives without fabricated fields or narrowed revisions."""
    endpoint = tmp_path_factory.mktemp("copy_source") / "sock"
    owner = b"2" * 32
    description = (
        struct.pack("<H", 49) + native_bytes(b"pane.copy_mode") + struct.pack("<HQ", 0, 65536)
    )
    handshake = struct.pack("<HIQI", 2, 1048576, 65536, 1) + description
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as listener:
        listener.settimeout(0.7)
        listener.bind(str(endpoint) + ".native")
        listener.listen(1)

        def respond() -> None:
            """Negotiate the actual copy operation and deliver its source-qualified snapshot."""
            for operation, payload in ((0, handshake), (49, copy_mode_metadata(source=source))):
                with listener.accept()[0] as peer:
                    peer.settimeout(0.7)
                    received, arguments = read_native_frame(peer)
                    expected = (
                        native_bytes(b"") + struct.pack("<H", 2)
                        if operation == 0
                        else native_bytes(owner) + struct.pack("<Q", 1)
                    )
                    assert (received, arguments) == (operation, expected)
                    envelope = native_bytes(owner) + struct.pack("<HI", 0, 0) + payload
                    peer.sendall(
                        struct.pack("<4sHHI", b"TMXD", 2, operation, len(envelope)) + envelope
                    )

        with ThreadPoolExecutor(max_workers=1) as worker:
            response = worker.submit(respond)
            with tmux_cxx.ServerConnection(str(endpoint)) as connection:
                snapshot = connection.copy_mode(1)
                assert snapshot.mode is not None
                observed = snapshot.mode.source
                assert observed.revision == 2**63 + 17 and observed.complete
                assert not hasattr(snapshot.mode, "source_revision")
                if struct.unpack_from("<H", source)[0] == 0:
                    assert isinstance(observed, tmux_cxx.ProgramHistorySource)
                    assert observed.history_lines == 0
                    assert not observed.alternate_screen and not observed.history_gap
                    assert not hasattr(observed, "prefix_discarded")
                else:
                    assert isinstance(observed, tmux_cxx.CommandOutputSource)
                    assert observed.prefix_discarded
                    assert not hasattr(observed, "history_lines")
                    assert not hasattr(observed, "alternate_screen")
                    assert not hasattr(observed, "history_gap")
            response.result(timeout=0.7)
