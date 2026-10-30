#pragma once

#include "key_table/key_binding.hpp"
#include "window_link/operations/next_window_command.hpp"

namespace tmux_cxx {
/** @brief Bind prefix-n to the invoking session's next window membership by index. */
struct NextWindowKeyBinding {
    static constexpr key_table::KeyBindingDescription description{
        .table = "prefix",
        .key = key_table::KeyCode{'n'},
        .command = NextWindowCommand::description.name,
        .notes = NextWindowCommand::notes};
    ///< Canonical command retains its selection and after-hook support facts.
};
} // namespace tmux_cxx
