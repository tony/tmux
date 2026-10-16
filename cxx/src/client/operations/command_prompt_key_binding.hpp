#pragma once

#include "client/operations/command_prompt_command.hpp"
#include "key_table/key_binding.hpp"

namespace tmux_cxx {
/** @brief Admit the canonical command-prompt from the default prefix-colon binding. */
struct CommandPromptKeyBinding {
    static constexpr std::array commands{CommandPromptCommand::description.name};
    ///< Canonical command required from the immutable command catalog.
    static constexpr key_table::KeyBindingDescription description{
        .table = "prefix",
        .key = key_table::KeyCode{':'},
        .command = CommandPromptCommand::description.name,
        .operations = {},
        .notes = CommandPromptCommand::notes,
        .commands = commands}; ///< Default key and command-owned support contract.
    /** @brief Capture selection and hold suffix keys before the queued command opens its editor. */
    static Result<key_table::KeyBindingEffect> execute(key_table::KeyBindingInvocation &invocation);
};
} // namespace tmux_cxx
