#pragma once

#include "protocol/native/operation_registry.hpp"

namespace tmux_cxx {
/** @brief Register hook assignment and inspection against the shared server implementation. */
Result<void> register_hook_operations(protocol::native::OperationRegistry &registry);
} // namespace tmux_cxx
