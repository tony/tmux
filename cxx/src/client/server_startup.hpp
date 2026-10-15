#pragma once

#include "client/server_endpoint.hpp"
#include "platform/posix/owned_fd.hpp"

#include <chrono>
#include <stop_token>

namespace tmux_cxx {
/** @brief Authorize daemon creation independently of the selected wire protocol. */
enum class ServerStartPolicy { never, if_absent };

/** @brief Connect or start this executable's daemon under an owned startup lock.
 *
 * R commits daemon persistence; earlier cancellation targets startup-owned processes.
 * Sends no tmux commands; callers own any subsequent mutation uncertainty.
 */
Result<posix::OwnedFd> connect_or_start_server(const ServerEndpoint &endpoint,
                                               ServerStartPolicy policy,
                                               std::chrono::steady_clock::time_point deadline,
                                               std::stop_token cancellation = {});
} // namespace tmux_cxx
