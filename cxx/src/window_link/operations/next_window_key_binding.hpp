#pragma once

#include "key_table/key_binding.hpp"
#include "window_link/operations/next_window_command.hpp"

#include <array>

namespace tmux_cxx {
/** @brief Bind prefix-n to the invoking session's next window membership by index. */
struct NextWindowKeyBinding {
    static constexpr std::array commands{NextWindowCommand::description.name};
    ///< Canonical command required from the immutable command catalog.
    /** @brief Declare tmux's next-window key and its command dependency. */
    static constexpr key_table::KeyBindingDescription description{
        .table = "prefix",
        .key = key_table::KeyCode{'n'},
        .command = NextWindowCommand::description.name,
        .operations = {},
        .notes = NextWindowCommand::notes,
        .commands = commands};
    /** @brief Queue forward selection while retaining its suffix through command hooks. */
    static Result<key_table::KeyBindingEffect> execute(key_table::KeyBindingInvocation &invocation);
};
} // namespace tmux_cxx
