#pragma once

#include "client/client_selection.hpp"
#include "commands/command_list.hpp"

#include <tmux_cxx/identity.hpp>
#include <tmux_cxx/key_table/key_code.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace tmux_cxx {
class Server;
namespace commands {
struct CommandInvocation;
} // namespace commands
namespace key_table {
/** @brief Retain one normalized key's immutable command body independently of table mutation. */
struct KeyBinding {
    KeyCode key;                     ///< Normalized identity used for lookup and snapshots.
    commands::CommandList commands;  ///< Shared definitions; each admission owns its execution.
    std::optional<std::string> note; ///< User-supplied description, independent of command syntax.
};
/** @brief Declare one default key's canonical command and literal arguments. */
struct KeyBindingDescription {
    std::string_view table;   ///< Named table containing this binding.
    KeyCode key;              ///< Normalized key selecting this binding.
    std::string_view command; ///< Tmux command name used in errors and discovery.
    std::span<const std::string_view> arguments{};
    ///< Literal arguments excluding the command name; storage outlives the catalog.
    std::span<const std::string_view> notes{};
    ///< Borrowed entity-owned support facts, independent of protocol role policy.
};

/** @brief Supply the live server, optional invoking client, and resolved membership to one matched
 * binding.
 */
struct KeyBindingInvocation {
    Server &server;                 ///< Authoritative server whose operation the binding invokes.
    std::optional<ClientId> client; ///< Absent for server-owned commands injecting mode keys.
    ClientSelection selection; ///< Session-owned membership and pane resolved before invocation.
    bool retry_key_on_backpressure = true; ///< Clear after effects make retrying the key unsafe.
    commands::CommandInvocation *ordered_command = nullptr;
    ///< Invocation-only insertion point preceding later client FIFO work.
    std::optional<ClientId> command_client = std::nullopt;
    ///< Effective client captured for clientless insertion, without acquiring its raw input.
};

/** @brief Report how one successful binding affects subsequent client terminal input. */
enum class KeyBindingEffect {
    client_selection_unchanged, ///< Keep routing terminal bytes to the resolved pane.
    pane_program_input_changed, ///< Resolve pane input capacity before routing further bytes.
    client_prompt_changed, ///< Yield retained input until the prompt or its command root advances.
    client_commands_admitted ///< Hold suffix input until the admitted root and its hooks finish.
};
} // namespace key_table
} // namespace tmux_cxx
