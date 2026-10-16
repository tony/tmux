#pragma once

#include "client/client_action.hpp"
#include "commands/command.hpp"
#include "commands/command_arguments.hpp"
#include "hook/hook_description.hpp"

#include <tmux_cxx/protocol/native/operation.hpp>

#include <span>
#include <string_view>

namespace tmux_cxx::commands {
/** @brief Declare one canonical command's syntax, operation requirements, and immutable support
 * facts. */
struct CommandDescription {
    std::string_view name;   ///< Canonical stock spelling shared by every alias.
    std::string_view syntax; ///< Supported canonical synopsis, without a diagnostic prefix.
    std::span<const std::string_view> aliases; ///< Borrowed immutable alternate spellings.
    std::span<const protocol::native::OperationId>
        operations; ///< Borrowed native prerequisites validated before freezing.
    ClientContinuation continuation = ClientContinuation::unchanged;
    ///< Successful attachment behavior inspected before group execution.
    CommandOutput output = CommandOutput::none;
    ///< Successful command-stream output inspected before group execution.
    bool default_command = false; ///< Select this command for argument-free stock startup.
    std::span<const std::string_view> notes{};
    ///< Entity-owned support facts whose storage outlives the catalog.
    std::span<const ClientActionId> client_actions{};
    ///< Client-local prerequisites, independent of native wire exposure.
    std::optional<HookDescription> after_hook{};
    ///< Command-owned declaration; execution supplies its target when the hook applies.
    std::optional<CommandArgumentSyntax> arguments{};
    ///< Declared flag parsing shared by typed requests and captured command hook facts.
};
} // namespace tmux_cxx::commands
