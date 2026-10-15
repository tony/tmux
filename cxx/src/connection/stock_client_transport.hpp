#pragma once

#include "platform/posix/owned_fd.hpp"
#include "protocol/tmux/stock_client_identification.hpp"

#include <chrono>
#include <variant>

namespace tmux_cxx::connection {
/** @brief Retain partial byte delivery and the one-time descriptor transfer across readiness turns.
 */
struct StockClientWriteProgress {
    std::size_t bytes_sent = 0;   ///< Bytes accepted by the socket, excluding any unsent suffix.
    bool descriptor_sent = false; ///< True only after a positive descriptor-bearing sendmsg.
};

/** @brief Wait for a socket condition under a caller-owned monotonic deadline. */
Result<void> await_stock_socket(int descriptor, short events,
                                std::chrono::steady_clock::time_point deadline);
/** @brief Preserve the only connect failures that can authorize an explicit daemon startup. */
enum class AbsentServerSocket { missing, refused };
/** @brief Distinguish a connected socket from an absent endpoint without parsing error text. */
using StockServerConnectAttempt = std::variant<posix::OwnedFd, AbsentServerSocket>;
/** @brief Attempt a connection while retaining ENOENT and ECONNREFUSED as typed absence. */
Result<StockServerConnectAttempt>
try_connect_stock_server(std::string_view socket_path,
                         std::chrono::steady_clock::time_point deadline);
/** @brief Connect an explicit Unix endpoint without launching or replacing a server. */
Result<posix::OwnedFd> connect_stock_server(std::string_view socket_path,
                                            std::chrono::steady_clock::time_point deadline);
/** @brief Attempt one nonblocking frame write and preserve descriptor ownership across short
 * writes.
 * @return True after complete delivery; false when another socket readiness turn is required.
 */
Result<bool> advance_stock_client_frame(int socket_fd,
                                        const protocol::tmux::StockClientFrame &frame,
                                        int passed_descriptor, StockClientWriteProgress &progress);
/** @brief Deliver a frame completely within the command exchange's existing deadline. */
Result<void> send_stock_client_frame(int socket_fd, const protocol::tmux::StockClientFrame &frame,
                                     int passed_descriptor,
                                     std::chrono::steady_clock::time_point deadline);
} // namespace tmux_cxx::connection
