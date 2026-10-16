"""Verify generated language contracts use the owning C++ declaration."""

from dataclasses import replace
from pathlib import Path
from zipfile import ZipFile

import pytest

from support.check_packages import inspect_python_wheel
from support.codegen.exposure import canonical_brief, compiled_contract, field, load, snapshot_brief


@pytest.mark.parametrize("tag", ["@ingroup panes", r"\ingroup panes", "@see PaneSnapshot"])
def test_binding_briefs_exclude_doxygen_tags(tag: str) -> None:
    """Wrapped binding briefs preserve prose while excluding trailing documentation metadata."""
    assert (
        canonical_brief(f"Copy retained pane\n * state.\n * {tag}") == "Copy retained pane state."
    )


def test_snapshot_brief_is_scoped_to_its_declaring_type() -> None:
    """Repeated field names resolve inside their declared snapshot type."""
    exposure = load()
    renamed = next(value for value in exposure.snapshots if value.type == "SessionRenamedEvent")
    closed = next(value for value in exposure.snapshots if value.type == "SessionClosedEvent")
    assert snapshot_brief(renamed, "session") == "Renamed session identity."
    assert snapshot_brief(closed, "session") == "Removed session identity."


def test_request_kind_preserves_the_public_parameter_type() -> None:
    """Native optional timeouts retain exact checks without widening facade signatures."""
    exposure = load()
    operation = next(value for value in exposure.operations if value.type == "WaitPaneOutput")
    timeout = field(
        {"name": "timeout_ms", "kind": "milliseconds", "request_kind": "optional_milliseconds"}
    )
    operation = replace(operation, parameters=(*operation.parameters[:-1], timeout))
    contract = compiled_contract(replace(exposure, operations=(operation,)))
    assert (
        "Result<std::string>(ServerConnection::*)(PaneId, std::string, std::uint32_t)" in contract
    )
    assert (
        "decltype(WaitPaneOutput::Request::timeout_ms), std::optional<std::uint32_t>>" in contract
    )
    with pytest.raises(ValueError, match="request_kind"):
        field({"name": "timeout_ms", "kind": "milliseconds", "request_kind": "invented"})


@pytest.mark.parametrize("missing", [None, "tmux_cxx/_native.pyi", "tmux_cxx/py.typed"])
def test_python_wheel_requires_typing_payload(tmp_path: Path, missing: str | None) -> None:
    """Reject wheels missing native declarations or their typed-package marker."""
    archive = tmp_path / "tmux_cxx.whl"
    root = Path(__file__).resolve().parents[2]
    with ZipFile(archive, "w") as package:
        package.writestr("bin/tmux-cxx", b"")
        package.write(
            root / "third_party/licenses/tmux_window_name.txt",
            "share/tmux-cxx/licenses/tmux_window_name.txt",
        )
        for name, content in (
            ("tmux_cxx/_native.pyi", "class ServerConnection: ...\n"),
            ("tmux_cxx/py.typed", ""),
        ):
            if name != missing:
                package.writestr(name, content)
    if missing is None:
        inspect_python_wheel(archive)
    else:
        with pytest.raises(RuntimeError, match="Python wheel is missing") as rejected:
            inspect_python_wheel(archive)
        assert missing in str(rejected.value)
