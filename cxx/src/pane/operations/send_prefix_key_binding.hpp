#pragma once

#include "key_table/key_binding.hpp"

namespace tmux_cxx {
/** @brief Bind C-b in the prefix table to send the session's primary prefix to its selected pane.
 */
struct SendPrefixKeyBinding {
    static constexpr key_table::KeyBindingDescription description{
        "prefix", key_table::control_key('b'), "send-prefix"};
    ///< Canonical command resolves the primary prefix and pane mode at execution.
};
} // namespace tmux_cxx
