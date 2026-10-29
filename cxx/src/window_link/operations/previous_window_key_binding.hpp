#pragma once

#include "key_table/key_binding.hpp"
#include "window_link/operations/previous_window_command.hpp"

#include <array>

namespace tmux_cxx {
/** @brief Bind prefix-p to the invoking session's previous window membership by index. */
struct PreviousWindowKeyBinding {
    static constexpr std::array commands{PreviousWindowCommand::description.name};
    ///< Canonical command required from the immutable command catalog.
    /** @brief Declare tmux's previous-window key and its command dependency. */
    static constexpr key_table::KeyBindingDescription description{
        .table = "prefix",
        .key = key_table::KeyCode{'p'},
        .command = PreviousWindowCommand::description.name,
        .operations = {},
        .notes = PreviousWindowCommand::notes,
        .commands = commands};
    /** @brief Queue backward selection while retaining its suffix through command hooks. */
    static Result<key_table::KeyBindingEffect> execute(key_table::KeyBindingInvocation &invocation);
};
} // namespace tmux_cxx
