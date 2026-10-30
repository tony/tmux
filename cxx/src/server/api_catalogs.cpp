#include "server/api_catalogs.hpp"
#include "hook/register_commands.hpp"
#include "hook/register_operations.hpp"

#include "client/operations/open_client_prompt.hpp"
#include "client/operations/request_client_detach.hpp"
#include "client/register_commands.hpp"
#include "client/register_key_bindings.hpp"
#include "client/register_operations.hpp"
#include "commands/command_registry.hpp"
#include "commands/register_option_commands.hpp"
#include "configuration/source_file_command.hpp"
#include "key_table/key_binding_registry.hpp"
#include "key_table/register_commands.hpp"
#include "key_table/register_operations.hpp"
#include "pane/pane_hooks.hpp"
#include "pane/register_commands.hpp"
#include "pane/register_key_bindings.hpp"
#include "pane/register_operations.hpp"
#include "paste_buffer/register_commands.hpp"
#include "paste_buffer/register_key_bindings.hpp"
#include "paste_buffer/register_operations.hpp"
#include "protocol/native/operation_registry.hpp"
#include "server/register_operations.hpp"
#include "server/state.hpp"
#include "session/register_commands.hpp"
#include "session/register_operations.hpp"
#include "session/session_hooks.hpp"
#include "wait_channel/register_commands.hpp"
#include "wait_channel/register_operations.hpp"
#include "window/register_commands.hpp"
#include "window/register_key_bindings.hpp"
#include "window/register_operations.hpp"
#include "window/window_hooks.hpp"
#include "window_link/register_commands.hpp"
#include "window_link/register_key_bindings.hpp"
#include "window_link/register_operations.hpp"

#include <tmux_cxx/protocol/native/api_operations.hpp>

#include <utility>

namespace tmux_cxx {
const ServerApiCatalogs &ServerApiCatalogs::borrow(const Server &server) noexcept {
    return server.state_->api_catalogs;
}

Result<ServerApiCatalogs> build_server_api_catalogs() {
    auto client_actions =
        ClientActionCatalog::from_actions<OpenClientPrompt, RequestClientDetach>();
    if (!client_actions)
        return std::unexpected(client_actions.error());
    protocol::native::OperationRegistry native_registry;
    if (auto registration = register_server_operations(native_registry); !registration) {
        return std::unexpected(registration.error());
    }
    if (auto registration = register_session_operations(native_registry); !registration) {
        return std::unexpected(registration.error());
    }
    if (auto registration = register_pane_operations(native_registry); !registration) {
        return std::unexpected(registration.error());
    }
    if (auto registration = register_window_operations(native_registry); !registration) {
        return std::unexpected(registration.error());
    }
    if (auto registration = register_window_link_operations(native_registry); !registration) {
        return std::unexpected(registration.error());
    }
    if (auto registration = register_client_operations(native_registry); !registration) {
        return std::unexpected(registration.error());
    }
    if (auto registration = register_paste_buffer_operations(native_registry); !registration) {
        return std::unexpected(registration.error());
    }
    if (auto registration = register_wait_channel_operations(native_registry); !registration) {
        return std::unexpected(registration.error());
    }
    if (auto registration = register_hook_operations(native_registry); !registration)
        return std::unexpected(registration.error());
    if (auto registration = register_key_table_operations(native_registry); !registration)
        return std::unexpected(registration.error());
    auto native_operations = std::move(native_registry).freeze(protocol::native::api_operations());
    if (!native_operations) {
        return std::unexpected(native_operations.error());
    }
    commands::CommandRegistry command_registry;
    if (auto registration = command_registry.add<configuration::SourceFileCommand>(); !registration)
        return std::unexpected(registration.error());
    if (auto registration = register_option_commands(command_registry); !registration) {
        return std::unexpected(registration.error());
    }
    if (auto registration = register_wait_channel_commands(command_registry); !registration) {
        return std::unexpected(registration.error());
    }
    if (auto registration = register_hook_commands(command_registry); !registration)
        return std::unexpected(registration.error());
    if (auto registration = register_session_commands(command_registry); !registration) {
        return std::unexpected(registration.error());
    }
    if (auto registration = register_pane_commands(command_registry); !registration) {
        return std::unexpected(registration.error());
    }
    if (auto registration = register_client_commands(command_registry); !registration) {
        return std::unexpected(registration.error());
    }
    if (auto registration = register_paste_buffer_commands(command_registry); !registration) {
        return std::unexpected(registration.error());
    }
    if (auto registration = register_window_commands(command_registry); !registration) {
        return std::unexpected(registration.error());
    }
    if (auto registration = register_window_link_commands(command_registry); !registration) {
        return std::unexpected(registration.error());
    }
    if (auto registration = register_key_table_commands(command_registry); !registration)
        return std::unexpected(registration.error());
    auto command_catalog = std::move(command_registry).freeze(*native_operations, *client_actions);
    if (!command_catalog) {
        return std::unexpected(command_catalog.error());
    }
    std::vector<HookDescription> command_hooks;
    for (const auto &description : command_catalog->descriptions())
        if (description.after_hook)
            command_hooks.push_back(*description.after_hook);
    auto hooks =
        HookCatalog::from_definitions({session_hooks::descriptions, window_hooks::descriptions,
                                       pane_hooks::descriptions, command_hooks});
    if (!hooks)
        return std::unexpected(hooks.error());
    key_table::KeyBindingRegistry key_binding_registry;
    if (auto registration = register_pane_key_bindings(key_binding_registry); !registration) {
        return std::unexpected(registration.error());
    }
    if (auto registration = register_client_key_bindings(key_binding_registry); !registration) {
        return std::unexpected(registration.error());
    }
    if (auto registration = register_paste_buffer_key_bindings(key_binding_registry);
        !registration) {
        return std::unexpected(registration.error());
    }
    if (auto registration = register_window_key_bindings(key_binding_registry); !registration) {
        return std::unexpected(registration.error());
    }
    if (auto registration = register_window_link_key_bindings(key_binding_registry);
        !registration) {
        return std::unexpected(registration.error());
    }
    auto key_tables = std::move(key_binding_registry).freeze(*command_catalog);
    if (!key_tables) {
        return std::unexpected(key_tables.error());
    }
    return ServerApiCatalogs{std::move(*native_operations), std::move(*command_catalog),
                             std::move(*key_tables), std::move(*client_actions), std::move(*hooks)};
}
} // namespace tmux_cxx
