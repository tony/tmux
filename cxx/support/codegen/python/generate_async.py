"""Generate explicit asyncio operations from compiled Python signatures and native exposure."""

from __future__ import annotations

import argparse
import ast
import subprocess
import sys
import textwrap
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from exposure import ROOT, brief, load, write


def native_methods(path: Path) -> dict[str, ast.FunctionDef]:
    """Read compiled connection signatures and reject ambiguous or missing method declarations."""
    module = ast.parse(path.read_text())
    connection = next(
        node
        for node in module.body
        if isinstance(node, ast.ClassDef) and node.name == "ServerConnection"
    )
    methods: dict[str, ast.FunctionDef] = {}
    for node in connection.body:
        if isinstance(node, ast.FunctionDef):
            if node.name in methods:
                raise ValueError(f"ambiguous compiled signature: {node.name}")
            methods[node.name] = node
    return methods


def documentation(text: str, indent: str = "        ") -> list[str]:
    """Wrap canonical function documentation within the Python source width."""
    if len(indent) + len(text) + 6 <= 100:
        return [f'{indent}"""{text}"""']
    return [
        f'{indent}"""',
        *[
            indent + line
            for line in textwrap.wrap(
                text, width=100 - len(indent), break_long_words=False, break_on_hyphens=False
            )
        ],
        f'{indent}"""',
    ]


def declarations(native_stub: Path) -> str:
    """
    Generate every exposed asynchronous method with its exact compiled arguments and result type.
    """
    exposure = load()
    methods = native_methods(native_stub)
    selected = [operation.method for operation in exposure.operations]
    selected += [stream.subscribe for stream in exposure.streams]
    imports = {"NativeRequestScope", "ServerConnection", "SessionEventStream"}
    builtins = {"int", "str", "bytes", "bool", "float", "list", "tuple", "None"}
    for name in selected:
        method = methods[name]
        annotations = [argument.annotation for argument in method.args.args]
        annotations += [method.returns, *method.args.defaults]
        for annotation in annotations:
            if annotation is not None:
                imports.update(
                    node.id for node in ast.walk(annotation) if isinstance(node, ast.Name)
                )
    imports -= builtins
    lines = [
        '"""Generated typed asyncio control of the persistent C++ server; do not edit."""',
        "",
        "from __future__ import annotations",
        "",
        "from typing import Self",
        "",
        "from ._native import (",
        *[f"    {name}," for name in sorted(imports)],
        ")",
        "from .async_request_scheduler import AsyncRequestScheduler",
        "from .session_event_stream import AsyncSessionEventStream",
        "",
        "",
        "class AsyncServerConnection:",
        '    """Await typed native operations without owning persistent server entities."""',
        "",
        '    __slots__ = ("_scheduler",)',
        "",
        "    def __init__(",
        "        self, socket: str, *, timeout_ms: int = 900, max_pending: int = 16,",
        "        request_workers: int = 2, wait_workers: int = 2,",
        "    ) -> None:",
        '        """Configure a native endpoint and bounded workers without opening sockets."""',
        "        self._scheduler = AsyncRequestScheduler(",
        "            ServerConnection(socket), timeout_ms=timeout_ms, max_pending=max_pending,",
        "            request_workers=request_workers, wait_workers=wait_workers,",
        "        )",
    ]
    for operation in exposure.operations:
        method = methods[operation.method]
        if method.returns is None:
            raise ValueError(f"missing compiled result annotation: {operation.method}")
        result = ast.unparse(method.returns)
        parameters = ast.unparse(method.args)
        arguments = ", ".join(argument.arg for argument in method.args.args[1:])
        lines += [
            "",
            f"    async def {method.name}({parameters}) -> {result}:",
            *documentation(brief(method.name)),
            f"        def invoke(scope: NativeRequestScope) -> {result}:",
            f'            """Invoke {operation.identity} through this request\'s native scope."""',
            f"            return self._scheduler.scoped_connection(scope)."
            f"{method.name}({arguments})",
            "",
            f'        return await self._scheduler.submit("{operation.identity}", '
            f"invoke, may_wait={operation.may_wait})",
        ]
    for stream in exposure.streams:
        method = methods[stream.subscribe]
        lines += [
            "",
            f"    async def {method.name}(self) -> AsyncSessionEventStream:",
            *documentation(brief(method.name)),
            "        def invoke(scope: NativeRequestScope) -> SessionEventStream:",
            '            """Establish an observer independent of its creation request scope."""',
            f"            return self._scheduler.scoped_connection(scope).{method.name}()",
            "",
            '        native = await self._scheduler.submit("session.observe", '
            "invoke, abandon=SessionEventStream.close)",
            "        return AsyncSessionEventStream(native, scheduler=self._scheduler)",
        ]
    lines += [
        "",
        "    def close(self) -> None:",
        '        """Stop request admission and signal owned work without joining workers."""',
        "        self._scheduler.close()",
        "",
        "    async def aclose(self) -> None:",
        '        """Drain native requests and delivery through repeated caller cancellation."""',
        "        await self._scheduler.aclose()",
        "",
        "    async def __aenter__(self) -> Self:",
        '        """Bind this connection to the current event loop without starting a daemon."""',
        "        self._scheduler.bind_loop()",
        "        return self",
        "",
        "    async def __aexit__(",
        "        self, exc_type: object | None, exc_value: object | None, "
        "traceback: object | None,",
        "    ) -> None:",
        '        """Drain work while preserving the context exception and persistent sessions."""',
        "        await self.aclose()",
        "",
    ]
    return subprocess.check_output(
        [
            sys.executable,
            "-m",
            "ruff",
            "format",
            "--config",
            str(ROOT / "pyproject.toml"),
            "--stdin-filename",
            "async_server_connection.py",
            "-",
        ],
        input="\n".join(lines),
        text=True,
    )


def main() -> None:
    """
    Generate source and installed asyncio facades or reject drift without changing either output.
    """
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--native-stub", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--check", action="store_true")
    arguments = parser.parse_args()
    content = declarations(arguments.native_stub)
    write(arguments.output, content, check=arguments.check)
    write(
        ROOT / "bindings/python/tmux_cxx/async_server_connection.py", content, check=arguments.check
    )


if __name__ == "__main__":
    main()
