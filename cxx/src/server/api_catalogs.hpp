#pragma once

#include "client/client_action_catalog.hpp"
#include "commands/command_catalog.hpp"
#include "key_table/key_table_catalog.hpp"
#include "protocol/native/operation_catalog.hpp"

namespace tmux_cxx {
/** @brief Own immutable operation, client-action, command, and key-table catalogs for one server.
 */
struct ServerApiCatalogs {
    protocol::native::OperationCatalog native_operations; ///< Typed native API lookup.
    commands::CommandCatalog stock_commands;              ///< Typed stock command lookup.
    key_table::KeyTableCatalog key_tables;                ///< Typed interactive binding lookup.
    ClientActionCatalog client_actions;                   ///< Linked client actions and effects.
};

/** @brief Register every entity API, validate cross-catalog references, and freeze its catalogs.
 */
Result<ServerApiCatalogs> build_server_api_catalogs();
} // namespace tmux_cxx
