#pragma once

#include "client/client_action_catalog.hpp"
#include "commands/command_catalog.hpp"
#include "hook/hook_catalog.hpp"
#include "key_table/key_table_catalog.hpp"
#include "protocol/native/operation_catalog.hpp"

namespace tmux_cxx {
class Server;
/** @brief Own immutable operation, client-action, command, key-table, and hook catalogs for one
 * server.
 */
struct ServerApiCatalogs {
    /** @brief Borrow the server's validated catalogs until server destruction. */
    static const ServerApiCatalogs &borrow(const Server &server) noexcept;
    protocol::native::OperationCatalog native_operations; ///< Typed native API lookup.
    commands::CommandCatalog stock_commands;              ///< Typed stock command lookup.
    key_table::KeyTableCatalog key_tables;                ///< Typed interactive binding lookup.
    ClientActionCatalog client_actions;                   ///< Linked client actions and effects.
    HookCatalog hooks;                                    ///< Entity-owned hook declarations.
};

/** @brief Register every entity API, validate cross-catalog references, and freeze its catalogs.
 */
Result<ServerApiCatalogs> build_server_api_catalogs();
} // namespace tmux_cxx
