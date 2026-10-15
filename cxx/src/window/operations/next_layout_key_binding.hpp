#pragma once

#include "key_table/key_binding.hpp"

#include <tmux_cxx/window/operations/next_layout.hpp>

#include <array>

namespace tmux_cxx {
/** @brief Bind prefix-Space to the invoking client's current shared window layout cycle. */
struct NextLayoutKeyBinding {
    static constexpr std::array operations{NextLayout::description.id};
    ///< Shared native prerequisites for this binding.
    static constexpr key_table::KeyBindingDescription description{
        "prefix", key_table::KeyCode{' '}, "next-layout",
        operations}; ///< Stock key and shared layout dependency.
    /** @brief Advance the selected shared window and re-resolve retained terminal input. */
    static Result<key_table::KeyBindingEffect> execute(key_table::KeyBindingInvocation &invocation);
};
} // namespace tmux_cxx
