#pragma once

#include "protocol/native/operation_registry.hpp"

namespace tmux_cxx {
/** @brief Register runtime key assignment and inspection against shared server state. */
Result<void> register_key_table_operations(protocol::native::OperationRegistry &registry);
} // namespace tmux_cxx
