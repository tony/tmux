#pragma once

#include "key_table/key_binding.hpp"

#include <tmux_cxx/window/operations/create_window.hpp>
#include <tmux_cxx/window_link/operations/select_window.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Bind prefix-c to creation and session-owned selection of a new shared window. */
struct CreateWindowKeyBinding {
    static constexpr std::array operations{CreateWindow::description.id,
                                           SelectWindow::description.id};
    ///< Creation and membership selection must both be registered.
    static constexpr key_table::KeyBindingDescription description{
        "prefix", key_table::KeyCode{'c'}, "new-window",
        operations}; ///< Default tmux creation key.
    /** @brief Create and select once, then re-resolve the invoking client's retained terminal
     * input.
     */
    static Result<key_table::KeyBindingEffect> execute(key_table::KeyBindingInvocation &invocation);
};
} // namespace tmux_cxx
