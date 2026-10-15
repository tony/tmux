#pragma once

#include "key_table/key_binding.hpp"
#include <tmux_cxx/pane/operations/select_pane.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Bind prefix-o to the next logical pane in the selected window. */
struct SelectNextPaneKeyBinding {
    static constexpr std::array operations{SelectPane::description.id};
    ///< Shared native prerequisites for this binding.
    /** @brief Declare tmux's default prefix-o mapping and pane-selection dependency. */
    static constexpr key_table::KeyBindingDescription description{"prefix", key_table::KeyCode{'o'},
                                                                  "select-pane", operations};
    /** @brief Resolve the next pane at execution, then invoke the typed selection operation. */
    static Result<key_table::KeyBindingEffect> execute(key_table::KeyBindingInvocation &invocation);
};
} // namespace tmux_cxx
