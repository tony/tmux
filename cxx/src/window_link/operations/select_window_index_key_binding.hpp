#pragma once

#include "key_table/key_binding.hpp"
#include "window_link/operations/select_window_command.hpp"

#include <array>

namespace tmux_cxx {
/** @brief Bind one default prefix digit to its exact session-owned window index. */
template <std::uint32_t Index>
    requires(Index < 10)
struct SelectWindowIndexKeyBinding {
    static constexpr std::array target{':', '=', static_cast<char>('0' + Index)};
    ///< Stable storage for the exact-index target in the invoking session.
    static constexpr std::array<std::string_view, 2> arguments{
        "-t", std::string_view{target.data(), target.size()}};
    ///< Preserve the existing canonical arguments observed by selection hooks.
    static constexpr std::array<std::string_view, 1> notes{
        "a missing digit index preserves selection and reports a bounded client error"};
    ///< Shared selection-failure behavior for every default digit binding.
    static constexpr key_table::KeyBindingDescription description{
        .table = "prefix",
        .key = key_table::KeyCode{static_cast<std::uint32_t>('0') + Index},
        .command = SelectWindowCommand::description.name,
        .arguments = arguments,
        .notes = notes}; ///< Canonical selection command and digit-specific failure behavior.
};
} // namespace tmux_cxx
