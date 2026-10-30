#pragma once

#include "key_table/key_binding.hpp"

namespace tmux_cxx {
/** @brief Bind prefix-d to detachment through the invoking client's command queue. */
struct DetachClientKeyBinding {
    static constexpr key_table::KeyBindingDescription description{"prefix", key_table::KeyCode{'d'},
                                                                  "detach-client"};
    ///< Canonical default command preserves the persistent session.
};
} // namespace tmux_cxx
