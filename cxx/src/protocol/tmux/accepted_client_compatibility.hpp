#pragma once

#include <tmux_cxx/protocol/tmux/protocol_profile.hpp>
#include <tmux_cxx/protocol/tmux/stock_connection_compatibility.hpp>

namespace tmux_cxx {
namespace commands {
class CommandCatalog;
}
namespace key_table {
class DefaultKeyBindingCatalog;
}
namespace protocol::tmux {
/** @brief Combine inbound protocol policy with frozen entity declarations and previously active
 * typed quirks. */
StockConnectionCompatibility
assess_accepted_client_compatibility(const TmuxProtocolProfile &profile, ConnectionMode mode,
                                     const commands::CommandCatalog &commands,
                                     const key_table::DefaultKeyBindingCatalog &keys,
                                     const StockConnectionCompatibility *previous = nullptr);
} // namespace protocol::tmux
} // namespace tmux_cxx
