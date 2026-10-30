#pragma once

#include "key_table/key_binding.hpp"

namespace tmux_cxx {
/** @brief Bind prefix-Space to the invoking client's current shared window layout cycle. */
struct NextLayoutKeyBinding {
    static constexpr key_table::KeyBindingDescription description{"prefix", key_table::KeyCode{' '},
                                                                  "next-layout"};
    ///< Canonical command cycles the selected shared window's layout.
};
} // namespace tmux_cxx
