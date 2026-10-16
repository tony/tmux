#pragma once

#include "commands/command_list.hpp"

namespace tmux_cxx {
/** @brief Define a hook body, preserving empty text as an occupied member with no commands. */
inline Result<commands::CommandList> define_hook_commands(const commands::CommandCatalog &catalog,
                                                          std::string_view text) {
    if (text.empty())
        return commands::CommandList{};
    return commands::CommandList::from_control_text(catalog, text);
}
} // namespace tmux_cxx
