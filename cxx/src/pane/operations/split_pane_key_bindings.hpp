#pragma once

#include "key_table/key_binding.hpp"

#include <array>

namespace tmux_cxx {
/** @brief Bind prefix-table percent to split the selected pane into left and right panes. */
struct SplitPaneLeftRightKeyBinding {
    static constexpr std::array<std::string_view, 1> arguments{"-h"};
    ///< Stock horizontal split flag.
    static constexpr key_table::KeyBindingDescription description{"prefix", key_table::KeyCode{'%'},
                                                                  "split-window", arguments};
    ///< Canonical command creates and selects a pane to the right.
};

/** @brief Bind prefix-table quote to split the selected pane into top and bottom panes. */
struct SplitPaneTopBottomKeyBinding {
    static constexpr key_table::KeyBindingDescription description{"prefix", key_table::KeyCode{'"'},
                                                                  "split-window"};
    ///< The default command orientation creates and selects a pane below.
};
} // namespace tmux_cxx
