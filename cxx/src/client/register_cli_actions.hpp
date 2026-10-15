#pragma once

#include "cli/action_registry.hpp"

namespace tmux_cxx {
/** @brief Register client-owned process actions before freezing CLI lookup. */
Result<void> register_client_cli_actions(cli::ActionRegistry &registry);
} // namespace tmux_cxx
