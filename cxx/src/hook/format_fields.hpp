#pragma once

#include "commands/format_field_catalog.hpp"
#include "hook/hook_invocation.hpp"

namespace tmux_cxx {
/** @brief Read captured hook facts without resolving live entities or interpreting substituted
 * text. */
std::optional<commands::FormatValue> read_hook_format_field(std::string_view name,
                                                            const HookInvocation &hook);
/** @brief Enumerate present hook fields with owned names and values that may borrow the invocation.
 */
std::vector<std::pair<std::string, commands::FormatValue>>
hook_format_fields(const HookInvocation &hook);
} // namespace tmux_cxx
