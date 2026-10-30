#pragma once

#include "protocol/native/framing.hpp"
#include <tmux_cxx/hook/hook_diagnostics_snapshot.hpp>

namespace tmux_cxx::protocol::native {
/** @brief Encode bounded copied failures with stable subject tags and exact argument bytes. */
void write_hook_diagnostics_snapshot(NativePayloadWriter &writer,
                                     const HookDiagnosticsSnapshot &snapshot);
/** @brief Decode failures while validating identities, closed tags, counts, and retained text. */
HookDiagnosticsSnapshot read_hook_diagnostics_snapshot(NativePayloadReader &reader);
} // namespace tmux_cxx::protocol::native
