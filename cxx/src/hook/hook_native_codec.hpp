#pragma once

#include "protocol/native/framing.hpp"
#include <tmux_cxx/hook/hook_table_snapshot.hpp>

namespace tmux_cxx::protocol::native {
/** @brief Encode an explicit global or entity hook owner with stable native tags. */
void write_hook_owner(NativePayloadWriter &writer, HookOwner owner);
/** @brief Decode a closed owner tag, leaving live-identity validation to server execution. */
HookOwner read_hook_owner(NativePayloadReader &reader);
/** @brief Encode local assignments while preserving absent, empty, and indexed-empty states. */
void write_hook_table_snapshot(NativePayloadWriter &writer, const HookTableSnapshot &snapshot);
/** @brief Decode bounded assignments, rejecting invalid owners, scopes, duplicate names, and
 * unordered members. */
HookTableSnapshot read_hook_table_snapshot(NativePayloadReader &reader);
} // namespace tmux_cxx::protocol::native
