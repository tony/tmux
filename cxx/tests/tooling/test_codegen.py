"""Verify generated language contracts use the owning C++ declaration."""

from dataclasses import replace

import pytest

from support.codegen.exposure import compiled_contract, field, load, snapshot_brief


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
