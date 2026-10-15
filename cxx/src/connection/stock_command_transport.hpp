#pragma once

#include "platform/posix/owned_fd.hpp"

#include <tmux_cxx/connection/stock_command_result.hpp>
#include <tmux_cxx/protocol/tmux/protocol_profile.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <chrono>
#include <functional>
#include <span>
#include <string>

namespace tmux_cxx::connection {
/** @brief Supply a fresh command socket within the exchange's caller-owned absolute deadline. */
using StockCommandSocketOpener =
    std::move_only_function<Result<posix::OwnedFd>(std::chrono::steady_clock::time_point)>;

/** @brief Validate and exchange one bounded stock command through an explicitly owned socket
 * opener.
 *
 * Identification and arguments are encoded before the opener can connect or launch a daemon.
 */
Result<StockCommandResult>
exchange_stock_command(const protocol::tmux::TmuxProtocolProfile &profile,
                       std::string_view working_directory, std::span<const std::string> arguments,
                       StockCommandSocketOpener open_socket);
} // namespace tmux_cxx::connection
