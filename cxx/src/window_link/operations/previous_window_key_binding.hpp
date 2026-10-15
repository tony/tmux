#pragma once

#include "key_table/key_binding.hpp"
#include <tmux_cxx/window_link/operations/previous_window.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Bind prefix-p to the invoking session's previous window membership by index. */
struct PreviousWindowKeyBinding {
    static constexpr std::array operations{PreviousWindow::description.id};
    ///< Shared native prerequisites for this binding.
    /** @brief Declare tmux's previous-window key and its typed selection dependency. */
    static constexpr key_table::KeyBindingDescription description{"prefix", key_table::KeyCode{'p'},
                                                                  "previous-window", operations};
    /** @brief Resolve the previous live session membership, wrapping from the first index. */
    static Result<key_table::KeyBindingEffect> execute(key_table::KeyBindingInvocation &invocation);
};
} // namespace tmux_cxx
