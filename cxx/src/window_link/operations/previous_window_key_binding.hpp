#pragma once

#include "key_table/key_binding.hpp"
#include "window_link/operations/previous_window_command.hpp"

namespace tmux_cxx {
/** @brief Bind prefix-p to the invoking session's previous window membership by index. */
struct PreviousWindowKeyBinding {
    static constexpr key_table::KeyBindingDescription description{
        .table = "prefix",
        .key = key_table::KeyCode{'p'},
        .command = PreviousWindowCommand::description.name,
        .notes = PreviousWindowCommand::notes};
    ///< Canonical command retains its selection and after-hook support facts.
};
} // namespace tmux_cxx
