#pragma once

#include "key_table/key_binding.hpp"

namespace tmux_cxx {
/** @brief Bind prefix-] to the selected pane's default automatic paste operation. */
struct PasteTopBufferKeyBinding {
    static constexpr key_table::KeyBindingDescription description{"prefix", key_table::KeyCode{']'},
                                                                  "paste-buffer"};
    ///< Bare paste preserves the supported adaptation without requesting bracketed paste.
};
} // namespace tmux_cxx
