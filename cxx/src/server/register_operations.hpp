#pragma once

#include "protocol/native/operation_registry.hpp"

namespace tmux_cxx {
/** @brief Register server-owned observation operations before the native catalog freezes. */
Result<void> register_server_operations(protocol::native::OperationRegistry &registry);
} // namespace tmux_cxx
