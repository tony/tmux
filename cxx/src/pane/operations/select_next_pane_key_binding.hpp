#pragma once

#include "key_table/key_binding.hpp"

#include <array>

namespace tmux_cxx {
/** @brief Bind prefix-o to the next logical pane in the selected window. */
struct SelectNextPaneKeyBinding {
    static constexpr std::array<std::string_view, 2> arguments{"-t", ":.+"};
    ///< Resolve the next pane relative to the selected membership at execution.
    static constexpr key_table::KeyBindingDescription description{"prefix", key_table::KeyCode{'o'},
                                                                  "select-pane", arguments};
    ///< Canonical command preserves the default next-pane target.
};
} // namespace tmux_cxx
