#pragma once

#include "commands/command.hpp"
#include "hook/hook_command_arguments.hpp"

#include <tmux_cxx/hook/hook_owner.hpp>

namespace tmux_cxx {
/** @brief Resolve declaration-owned scope and a live stock target without changing entity
 * selection. */
Result<HookOwner> resolve_hook_assignment_owner(commands::CommandInvocation &invocation,
                                                const HookCommandTarget &target,
                                                std::optional<std::string_view> name);
/** @brief Resolve an exact hook execution target, preserving session-qualified window membership.
 */
Result<commands::CommandTarget> resolve_hook_target(commands::CommandInvocation &invocation,
                                                    std::optional<std::string_view> text);
/** @brief Select a command's optional hook target, falling back to queued/client context when
 * explicit lookup fails. */
Result<std::optional<commands::CommandTarget>>
resolve_command_hook_target(commands::CommandInvocation &invocation,
                            std::optional<std::string_view> text);
} // namespace tmux_cxx
