#pragma once

#include "client/client_selection.hpp"

#include <tmux_cxx/identity.hpp>
#include <tmux_cxx/key_table/key_code.hpp>
#include <tmux_cxx/protocol/native/operation.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <optional>
#include <span>
#include <string_view>

namespace tmux_cxx {
class Server;
namespace commands {
class CommandCatalog;
struct CommandInvocation;
} // namespace commands
namespace key_table {
/** @brief Declare one key-table entry and its operation or command prerequisites. */
struct KeyBindingDescription {
    std::string_view table;   ///< Named table containing this binding.
    KeyCode key;              ///< Normalized key selecting this binding.
    std::string_view command; ///< Tmux command name used in errors and discovery.
    std::span<const protocol::native::OperationId> operations;
    ///< Borrowed immutable prerequisites whose storage outlives the catalog.
    std::span<const std::string_view> notes{};
    ///< Borrowed entity-owned support facts, independent of protocol role policy.
    std::span<const std::string_view> commands{};
    ///< Canonical commands admitted through command lookup rather than native invocation.
};

/** @brief Supply the live server, optional invoking client, and resolved membership to one matched
 * binding.
 */
struct KeyBindingInvocation {
    Server &server;                 ///< Authoritative server whose operation the binding invokes.
    std::optional<ClientId> client; ///< Absent for server-owned commands injecting mode keys.
    ClientSelection selection; ///< Session-owned membership and pane resolved before invocation.
    std::optional<KeyCode> prefix;         ///< Effective primary prefix used by send-prefix.
    bool retry_key_on_backpressure = true; ///< Clear after effects make retrying the key unsafe.
    const commands::CommandCatalog *command_catalog = nullptr;
    ///< Immutable definitions borrowed only during this binding invocation.
    commands::CommandInvocation *ordered_command = nullptr;
    ///< Invocation-only insertion point preceding later client FIFO work.
};

/** @brief Report how one successful binding affects subsequent client terminal input. */
enum class KeyBindingEffect {
    client_selection_unchanged, ///< Keep routing terminal bytes to the resolved pane.
    client_selection_changed,   ///< Resolve the client's selected membership and pane again.
    pane_program_input_changed, ///< Resolve pane input capacity before routing further bytes.
    pane_mode_changed,          ///< Resolve the pane mode before interpreting retained keys.
    window_layout_changed,      ///< Resolve resized pane modes and input after window arrangement.
    client_prompt_changed, ///< Yield retained input until the prompt or its command root advances.
    client_commands_admitted, ///< Hold suffix input until the admitted root and its hooks finish.
    client_detached           ///< End input routing because the client attachment ended.
};
} // namespace key_table
} // namespace tmux_cxx
