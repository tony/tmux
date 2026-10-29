#pragma once

#include "commands/command.hpp"

namespace tmux_cxx {
/** @brief Expand a hook name and insert its effective members with a separate execution context.
 * @details Missing targets fall back to the recent session; unknown names insert no work.
 */
Result<void> fire_hook(commands::CommandInvocation &invocation,
                       std::optional<std::string_view> target, std::string_view name);
} // namespace tmux_cxx
