#pragma once

#include "key_table/key_binding.hpp"

#include <tmux_cxx/window/operations/next_layout.hpp>

namespace tmux_cxx {
/** @brief Bind prefix-Space to the invoking client's current shared window layout cycle. */
struct NextLayoutKeyBinding {
    static constexpr key_table::KeyBindingDescription description{
        "prefix", key_table::KeyCode{' '}, "next-layout",
        NextLayout::description.id}; ///< Stock key and shared layout dependency.
    /** @brief Advance the selected shared window and re-resolve retained terminal input. */
    static Result<key_table::KeyBindingEffect> execute(key_table::KeyBindingInvocation &invocation);
};
} // namespace tmux_cxx
