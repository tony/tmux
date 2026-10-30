#pragma once

#include "key_table/key_binding.hpp"

namespace tmux_cxx {
/** @brief Bind prefix-c to creation and session-owned selection of a new shared window. */
struct CreateWindowKeyBinding {
    static constexpr key_table::KeyBindingDescription description{"prefix", key_table::KeyCode{'c'},
                                                                  "new-window"};
    ///< Canonical command creates and selects one window in the current session.
};
} // namespace tmux_cxx
