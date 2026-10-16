#pragma once

#include "commands/command.hpp"
#include "hook/hook_command_arguments.hpp"

#include <tmux_cxx/hook/hook_owner.hpp>

namespace tmux_cxx {
/** @brief Resolve declaration-owned scope and a live stock target without changing entity
 * selection. */
Result<HookOwner> resolve_hook_command_target(commands::CommandInvocation &invocation,
                                              const HookCommandTarget &target,
                                              std::optional<std::string_view> name);
} // namespace tmux_cxx
