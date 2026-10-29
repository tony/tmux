#pragma once

#include "key_table/key_binding.hpp"
#include "window_link/operations/select_window_command.hpp"

#include <array>

namespace tmux_cxx {
/** @brief Admit an exact-index command using the current session without inventing target flags. */
Result<key_table::KeyBindingEffect>
select_window_index_for_key(key_table::KeyBindingInvocation &invocation, std::uint32_t index);

/** @brief Bind one default prefix digit to its exact session-owned window index. */
template <std::uint32_t Index>
    requires(Index < 10)
struct SelectWindowIndexKeyBinding {
    static constexpr std::array commands{SelectWindowCommand::description.name};
    ///< Canonical selection command required from the immutable command catalog.
    static constexpr std::array<std::string_view, 1> notes{
        "a missing digit index preserves selection and reports a bounded client error"};
    ///< Shared selection-failure behavior for every default digit binding.
    /** @brief Declare one compile-time digit mapping and its typed window-selection dependency. */
    static constexpr key_table::KeyBindingDescription description{
        .table = "prefix",
        .key = key_table::KeyCode{static_cast<std::uint32_t>('0') + Index},
        .command = SelectWindowCommand::description.name,
        .operations = {},
        .notes = notes,
        .commands = commands};
    /** @brief Resolve this digit's index against the invoking client's current session. */
    static Result<key_table::KeyBindingEffect>
    execute(key_table::KeyBindingInvocation &invocation) {
        return select_window_index_for_key(invocation, Index);
    }
};
} // namespace tmux_cxx
