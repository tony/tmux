"""Generate Node declarations from compile-validated C++ operation exposure."""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from exposure import (
    KINDS,
    ROOT,
    brief,
    callable_brief,
    declaration_brief,
    load,
    snapshot_brief,
    snapshot_type_brief,
    write,
)


def declarations() -> str:
    """Generate accurate promise, identity, byte, snapshot, and error types."""
    exposure = load()
    lines = [
        "// Generated from api/exposure.toml and C++ briefs; do not edit.",
        'import type { Buffer } from "node:buffer";',
        "",
    ]
    lines += [
        "/** Bound one admitted native request and its caller cancellation. */",
        "export interface RequestOptions {",
        "  /** Limit the whole request to 1 through 900 milliseconds. */",
        "  readonly timeoutMs?: number;",
        "  /** Cancel only this request and await its native retirement. */",
        "  readonly signal?: AbortSignal;",
        "}",
        "",
        "/** Bound connection admission and isolate ordinary requests from waits. */",
        "export interface ConnectionOptions {",
        "  /** Default request budget from 1 through 900 milliseconds; defaults to 900. */",
        "  readonly timeoutMs?: number;",
        "  /** Maximum queued, running, and undelivered requests; defaults to 16. */",
        "  readonly maxPending?: number;",
        "  /** Worker count for ordinary requests; defaults to 2. */",
        "  readonly requestWorkers?: number;",
        "  /** Separate worker count for observation waits; defaults to 2. */",
        "  readonly waitWorkers?: number;",
        "}",
        "",
    ]
    for snapshot in exposure.snapshots:
        lines += [f"/** {snapshot_type_brief(snapshot)} */", f"export interface {snapshot.type} {{"]
        for field in snapshot.fields:
            lines += [
                f"  /** {snapshot_brief(snapshot, field.name)} */",
                f"  readonly {field.node}: {KINDS[field.kind][1]};",
            ]
        lines += ["}", ""]
    for variant in exposure.variants:
        lines += [f"export type {variant.type} ="]
        lines += [
            f'  | ({alternative.type} & {{ readonly kind: "{alternative.kind}" }})'
            for alternative in variant.alternatives
        ]
        lines[-1] += ";"
        lines += [""]
    for stream in exposure.streams:
        options = f"{stream.type}Options"
        lines += [
            "/** Bound one stream wait and its cancellation to the caller. */",
            f"export interface {options} {{",
            "  /** Wait from 1 through 750 milliseconds before returning null. */",
            "  readonly timeoutMs?: number;",
            "  /** Close this stream when the caller aborts an admitted wait. */",
            "  readonly signal?: AbortSignal;",
            "}",
            "",
            f"/** {declaration_brief(stream.header, stream.type)} */",
            f"export interface {stream.type} extends AsyncIterable<{stream.item}> {{",
            f"  /** {callable_brief(stream.header, 'initial')} */",
            f"  readonly initial: {KINDS[stream.initial][1]};",
            f"  /** {callable_brief(stream.header, 'next')} */",
            f"  next(options?: {options}): Promise<{stream.item} | null>;",
            "  /** Iterate committed items until closure or cancellation. */",
            f"  events(options?: {options}): AsyncIterable<{stream.item}>;",
            f"  /** {callable_brief(stream.header, 'close')} */",
            "  close(): void;",
            "  /** Close this stream during asynchronous resource disposal. */",
            "  [Symbol.asyncDispose](): Promise<void>;",
            "}",
            "",
        ]
    lines += [
        "/** A native failure with its classification and operation context. */",
        "export interface TmuxError extends Error {",
        '  readonly name: "TmuxError";',
    ]
    lines += [f"  readonly {f.node}: {KINDS[f.kind][1]};" for f in exposure.error]
    lines += [
        "  /** Report native submission effects without promising rollback. */",
        '  readonly effects: "none" | "possible" | "reported_success";',
        "}",
        "",
        "/** Control a persistent server without owning its sessions. */",
        "export class ServerConnection {",
        f"  /** {brief('ServerConnection')} */",
        "  constructor(socket: string, options?: ConnectionOptions);",
    ]
    for operation in exposure.operations:
        parameters = [
            f"{p.node}{'?' if p.default is not None else ''}: "
            f"{'Uint8Array' if p.kind == 'bytes' else KINDS[p.kind][1]}"
            for p in operation.parameters
        ]
        parameters.append("options?: RequestOptions")
        lines += [
            f"  /** {brief(operation.method)} */",
            f"  {operation.node}({', '.join(parameters)}): Promise<{KINDS[operation.result][1]}>;",
        ]
    for stream in exposure.streams:
        lines += [
            f"  /** {brief(stream.subscribe)} */",
            f"  {stream.node}(options?: RequestOptions): Promise<{stream.type}>;",
        ]
    lines += [
        f"  /** {brief('close')} */",
        "  close(): void;",
        "  /** Close admission and await all owned native requests and deliveries. */",
        "  closeAsync(): Promise<void>;",
        "  /** Drain this connection during asynchronous resource disposal. */",
        "  [Symbol.asyncDispose](): Promise<void>;",
        "}",
        "",
    ]
    environment = dict(
        os.environ,
        PATH=str(ROOT / "_build/tools/node_current/bin") + os.pathsep + os.environ["PATH"],
    )
    return subprocess.check_output(
        [
            str(ROOT / "bindings/node/node_modules/.bin/oxfmt"),
            "-c",
            str(ROOT / "bindings/node/.oxfmtrc.json"),
            "--stdin-filepath",
            "index.d.ts",
        ],
        input="\n".join(lines),
        text=True,
        env=environment,
    )


def operation_contracts() -> str:
    """Generate typed operation arity and wait traits checked against native responses."""
    exposure = load()
    lines = [
        "// Generated from api/exposure.toml; do not edit.",
        "#pragma once",
    ]
    lines += [
        f"#include <tmux_cxx/{header}>"
        for header in dict.fromkeys(operation.header for operation in exposure.operations)
    ]
    lines += [
        "#include <tmux_cxx/protocol/native/api_operations.hpp>",
        "#include <cstddef>",
        "#include <optional>",
        "#include <string>",
        "#include <type_traits>",
        "#include <vector>",
        "",
        "/** @brief Typed binding admission contracts derived from native operation exposure. */",
        "namespace tmux_cxx::binding_exposure {",
        "/** @brief Describe the positional boundary and wait lane for one native operation. */",
        "template <class Op> struct NodeOperationContract;",
    ]
    for operation in exposure.operations:
        lines += [
            f"/** @brief Retain binding admission metadata for {operation.type}. */",
            f"template <> struct NodeOperationContract<{operation.type}> {{",
            "  /** @brief Identify the facade result retained until JavaScript delivery. */",
            f"  using result_type = {KINDS[operation.result][0]};",
            "  /** @brief Count native arguments before the optional request settings. */",
            f"  inline static constexpr std::size_t parameter_count = {len(operation.parameters)};",
            "  /** @brief Select the separate worker lane for operations that may wait. */",
            f"  inline static constexpr bool may_wait = {str(operation.may_wait).lower()};",
            f"  static_assert(({operation.type}::description.execution ==",
            "    protocol::native::OperationExecution::may_wait) == may_wait);",
            "};",
        ]
    lines += [
        "} // namespace tmux_cxx::binding_exposure",
        "",
    ]
    return "\n".join(lines)


def main() -> None:
    """Generate TypeScript declarations or reject drift in their contents."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--contracts-output", type=Path)
    arguments = parser.parse_args()
    write(ROOT / "bindings/node/index.d.ts", declarations(), check=arguments.check)
    if arguments.contracts_output is not None:
        write(arguments.contracts_output, operation_contracts(), check=arguments.check)


if __name__ == "__main__":
    main()
