"""Exercise startup configuration ownership through real clients and FIFO handshakes."""

import os
import selectors
import socket
import subprocess
import sys
from collections.abc import Generator
from contextlib import contextmanager
from pathlib import Path

import pytest
import tmux_cxx

from tests.compat.test_stock_clients import read_control_until
from tests.conftest import launch_server, run_stock_command, stock_fixture_environment


@contextmanager
def configuration_writer(path: Path) -> Generator[subprocess.Popen[bytes]]:
    """Wait for the owned reader's FIFO open, then hold acquisition until explicit input arrives."""
    with subprocess.Popen(
        [
            sys.executable,
            "-c",
            "import os,sys\n"
            "with open(sys.argv[1], 'wb', buffering=0) as fifo:\n"
            "    os.write(sys.stdout.fileno(), b'R')\n"
            "    fifo.write(sys.stdin.buffer.read())\n",
            str(path),
        ],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    ) as writer:
        try:
            assert writer.stdout is not None
            with selectors.DefaultSelector() as readiness:
                readiness.register(writer.stdout, selectors.EVENT_READ)
                assert readiness.select(timeout=0.75), "startup reader did not open its FIFO"
                assert os.read(writer.stdout.fileno(), 1) == b"R"
            yield writer
        finally:
            if writer.poll() is None:
                writer.kill()
            writer.communicate(timeout=0.15)


@contextmanager
def initial_stock_client(
    endpoint: list[str], environment: dict[str, str]
) -> Generator[subprocess.Popen[bytes]]:
    """Own the first stock client whose deletion requires completed startup configuration."""
    with subprocess.Popen(
        [*endpoint, "delete-buffer", "-b", "configured"],
        env=environment,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    ) as client:
        try:
            yield client
        finally:
            if client.poll() is None:
                client.kill()
            client.communicate(timeout=0.15)


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_first_stock_command_waits_for_nested_startup_configuration(
    tmp_path: Path, tmp_path_factory: pytest.TempPathFactory, fixture: str
) -> None:
    """Gate only the first stock queue through nested startup files while later clients progress."""
    startup = tmp_path / "startup.conf"
    nested = tmp_path / "nested.conf"
    os.mkfifo(startup, 0o600)
    os.mkfifo(nested, 0o600)
    daemon = launch_server(tmp_path_factory.mktemp("startup") / "socket", configuration=startup)
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    endpoint = [binary, "-N", "-f", "/dev/null", "-S", str(daemon.socket)]
    try:
        with initial_stock_client(endpoint, environment) as first:
            with configuration_writer(startup) as writer:
                assert first.poll() is None
                assert (
                    run_stock_command(
                        endpoint,
                        "display-message",
                        "-p",
                        "-l",
                        "responsive",
                        environment=environment,
                    )
                    == b"responsive\n"
                )
                with tmux_cxx.ServerConnection(str(daemon.socket)) as observer:
                    assert observer.sessions() == []
                    assert observer.paste_buffers() == []
                    client = next(client for client in observer.clients() if client.identified)
                    compatibility = observer.stock_client_compatibility(client.id)
                    assert (
                        "first_identified_client_starts_configuration" not in compatibility.quirks
                    )
                writer.communicate(input=f"source-file '{nested}'\n".encode(), timeout=0.75)
                assert writer.returncode == 0
            with configuration_writer(nested) as writer:
                assert first.poll() is None
                writer.communicate(input=b"set-buffer -b configured loaded\n", timeout=0.75)
                assert writer.returncode == 0
            _, errors = first.communicate(timeout=0.75)
            assert first.returncode == 0, errors
        with tmux_cxx.ServerConnection(str(daemon.socket)) as observer:
            assert observer.paste_buffers() == []
    finally:
        daemon.stop()


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_first_identified_client_starts_startup_before_older_unidentified_peer(
    tmp_path: Path, tmp_path_factory: pytest.TempPathFactory, fixture: str
) -> None:
    """Bypass an older unidentified socket and report the startup adaptation."""
    startup = tmp_path / "startup.conf"
    os.mkfifo(startup, 0o600)
    daemon = launch_server(tmp_path_factory.mktemp("startup") / "socket", configuration=startup)
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    endpoint = [binary, "-N", "-f", "/dev/null", "-S", str(daemon.socket)]
    try:
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as unidentified:
            unidentified.settimeout(0.75)
            unidentified.connect(str(daemon.socket))
            with initial_stock_client(endpoint, environment) as first:
                with configuration_writer(startup) as writer:
                    assert first.poll() is None
                    with tmux_cxx.ServerConnection(str(daemon.socket)) as observer:
                        identified = [client for client in observer.clients() if client.identified]
                        assert len(identified) == 1
                        compatibility = observer.stock_client_compatibility(identified[0].id)
                        assert (
                            "first_identified_client_starts_configuration" in compatibility.quirks
                        )
                    writer.communicate(input=b"set-buffer -b configured loaded\n", timeout=0.75)
                    assert writer.returncode == 0
                _, errors = first.communicate(timeout=0.75)
                assert first.returncode == 0, errors
    finally:
        daemon.stop()


@pytest.mark.parametrize("filename", ["startup;", "startup\\;"])
def test_startup_preserves_literal_filename(
    tmp_path: Path, tmp_path_factory: pytest.TempPathFactory, filename: str
) -> None:
    """Load the exact selected filename without interpreting packed command separators."""
    configuration = tmp_path / filename
    configuration.write_text("set-buffer -b configured loaded\n")
    daemon = launch_server(
        tmp_path_factory.mktemp("startup") / "socket", configuration=configuration
    )
    binary = os.environ["TMUX_CXX_MODERN_STOCK_CLIENT"]
    environment = stock_fixture_environment(binary)
    endpoint = [binary, "-N", "-f", "/dev/null", "-S", str(daemon.socket)]
    try:
        assert (
            run_stock_command(
                endpoint, "delete-buffer", "-b", "configured", environment=environment
            )
            == b""
        )
    finally:
        daemon.stop()


@pytest.mark.parametrize("fixture", ["TMUX_CXX_STOCK_CLIENT", "TMUX_CXX_MODERN_STOCK_CLIENT"])
def test_startup_survives_first_client_disconnect_and_shutdown_cancels_reader(
    tmp_path: Path, tmp_path_factory: pytest.TempPathFactory, fixture: str
) -> None:
    """Retain disconnected startup and retire its blocked descendant on shutdown."""
    startup = tmp_path / "startup.conf"
    nested = tmp_path / "nested.conf"
    os.mkfifo(startup, 0o600)
    os.mkfifo(nested, 0o600)
    daemon = launch_server(tmp_path_factory.mktemp("startup") / "socket", configuration=startup)
    binary = os.environ[fixture]
    environment = stock_fixture_environment(binary)
    endpoint = [binary, "-N", "-f", "/dev/null", "-S", str(daemon.socket)]
    try:
        with initial_stock_client(endpoint, environment) as first:
            with configuration_writer(startup) as writer:
                first.kill()
                first.communicate(timeout=0.15)
                assert (
                    run_stock_command(
                        endpoint,
                        "display-message",
                        "-p",
                        "-l",
                        "after-disconnect",
                        environment=environment,
                    )
                    == b"after-disconnect\n"
                )
                with tmux_cxx.ServerConnection(str(daemon.socket)) as observer:
                    assert observer.sessions() == []
                writer.communicate(
                    input=f"set-buffer -b retained loaded\nsource-file '{nested}'\n".encode(),
                    timeout=0.75,
                )
                assert writer.returncode == 0
            with configuration_writer(nested):
                with tmux_cxx.ServerConnection(str(daemon.socket)) as observer:
                    assert [buffer.name for buffer in observer.paste_buffers()] == ["retained"]
                daemon.stop()
    finally:
        daemon.stop()


def test_first_native_peer_starts_configuration_without_blocking_native_requests(
    tmp_path: Path, tmp_path_factory: pytest.TempPathFactory
) -> None:
    """Start configuration from a native peer and signal its committed effects."""
    startup = tmp_path / "startup.conf"
    os.mkfifo(startup, 0o600)
    daemon = launch_server(tmp_path_factory.mktemp("startup") / "socket", configuration=startup)
    try:
        with tmux_cxx.ServerConnection(str(daemon.socket)) as observer:
            assert observer.sessions() == []
            with configuration_writer(startup) as writer:
                assert observer.paste_buffers() == []
                writer.communicate(
                    input=b"set-buffer -b configured native\nwait-for -S startup-complete\n",
                    timeout=0.75,
                )
                assert writer.returncode == 0
            observer.wait_for_signal("startup-complete", 750)
            assert [buffer.name for buffer in observer.paste_buffers()] == ["configured"]
    finally:
        daemon.stop()


@pytest.mark.parametrize(
    ("fixture", "contents"),
    [
        pytest.param("TMUX_CXX_STOCK_CLIENT", "set-buffer -b missing\n", id="parse-3.4"),
        pytest.param(
            "TMUX_CXX_MODERN_STOCK_CLIENT", "delete-buffer -b missing\n", id="runtime-3.7"
        ),
    ],
)
@pytest.mark.parametrize("control", [False, True], ids=["ordinary", "control"])
def test_startup_errors_preserve_initial_command_success(
    tmp_path: Path,
    tmp_path_factory: pytest.TempPathFactory,
    fixture: str,
    contents: str,
    control: bool,
) -> None:
    """Preserve initial success and report control configuration causes before its guard."""
    startup = tmp_path / "startup.conf"
    startup.write_text(contents)
    daemon = launch_server(tmp_path_factory.mktemp("startup") / "socket", configuration=startup)
    binary = os.environ[fixture]
    arguments = [binary, "-N", "-f", "/dev/null", "-S", str(daemon.socket)]
    if control:
        arguments.append("-C")
    arguments.extend(["display-message", "-p", "-l", "INITIAL"])
    try:
        with subprocess.Popen(
            arguments,
            env=stock_fixture_environment(binary),
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        ) as client:
            try:
                if control:
                    assert client.stdin is not None and client.stdout is not None
                    records = read_control_until(client.stdout.fileno(), b"INITIAL\n%end ")
                    assert records.count(b"%config-error ") == 1
                    assert b"startup.conf:1:" in records
                    assert records.count(b"%begin ") == 1
                    assert records.index(b"%config-error ") < records.index(b"%begin ")
                    assert b"%error " not in records
                    client.stdin.write(b"\n")
                    client.stdin.flush()
                    output, errors = client.communicate(timeout=0.85)
                    assert b"%exit" in output
                else:
                    output, errors = client.communicate(timeout=0.85)
                    assert output == b"INITIAL\n"
                assert client.returncode == 0, errors
                assert errors == b""
            finally:
                if client.poll() is None:
                    client.kill()
                    client.communicate(timeout=0.15)
    finally:
        daemon.stop()
