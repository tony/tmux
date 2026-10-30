#pragma once

#include "protocol/native/framing.hpp"
#include <tmux_cxx/key_table/key_tables_snapshot.hpp>

namespace tmux_cxx::protocol::native {
/** @brief Encode named tables and copied bindings without exposing internal key identities. */
void write_key_tables_snapshot(NativePayloadWriter &writer, const KeyTablesSnapshot &snapshot);
/** @brief Decode bounded tables, rejecting invalid names, noncanonical keys, duplicate entries, and
 * unordered definitions. */
KeyTablesSnapshot read_key_tables_snapshot(NativePayloadReader &reader);
} // namespace tmux_cxx::protocol::native
