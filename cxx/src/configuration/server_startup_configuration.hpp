#pragma once

#include "configuration/startup_configuration.hpp"
#include <tmux_cxx/protocol/tmux/stock_connection_compatibility.hpp>

namespace tmux_cxx {
class Server;
/** @brief Resolve startup ownership and admit the first identified stock or native peer. */
class ServerStartupConfiguration {
  public:
    /** @brief Borrow startup state for one server scheduling or client admission turn. */
    static configuration::StartupConfiguration &borrow(Server &server) noexcept;
    /** @brief Observe startup state without changing retained causes or completion. */
    static const configuration::StartupConfiguration &borrow(const Server &server) noexcept;
    /** @brief Begin clientless startup once after a successful native request. */
    static Result<void> begin(Server &server, const commands::CommandCatalog &catalog);
    /** @brief Hold the first identified stock client and report any bypass of an older socket. */
    static Result<void> begin_stock(Server &server, const commands::CommandCatalog &catalog,
                                    ClientId initial_client,
                                    protocol::tmux::StockConnectionCompatibility &compatibility);
};
} // namespace tmux_cxx
