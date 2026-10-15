#pragma once

#include "platform/posix/owned_fd.hpp"
#include <tmux_cxx/tmux_error.hpp>

#include <string>

namespace tmux_cxx::connection {
/** @brief Open one owner-only startup lock without following symlinks or accepting hard links. */
Result<posix::OwnedFd> open_server_socket_lock(const std::string &path);
/** @brief Check the lock's owner, mode, link count, and current pathname without allocating. */
bool server_socket_lock_matches(int descriptor, const std::string &path) noexcept;
} // namespace tmux_cxx::connection
