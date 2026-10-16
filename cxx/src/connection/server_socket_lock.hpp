#pragma once

#include "platform/posix/owned_fd.hpp"
#include <tmux_cxx/tmux_error.hpp>

#include <string>

namespace tmux_cxx::connection {
/** @brief Release advisory ownership before descriptor closure wakes another starter. */
class ServerSocketLock {
  public:
    /** @brief Start without an open lock file. */
    ServerSocketLock() = default;
    /** @brief Adopt an opened lock file and its advisory release obligation. */
    explicit ServerSocketLock(posix::OwnedFd descriptor);
    /** @brief Release advisory ownership before closing the lock file. */
    ~ServerSocketLock();
    /** @brief Prevent duplicating startup ownership. */
    ServerSocketLock(const ServerSocketLock &) = delete;
    /** @brief Prevent sharing startup ownership through assignment. */
    ServerSocketLock &operator=(const ServerSocketLock &) = delete;
    /** @brief Transfer startup ownership and leave the source empty. */
    ServerSocketLock(ServerSocketLock &&) noexcept = default;
    /** @brief Release the previous lock before adopting another starter's ownership. */
    ServerSocketLock &operator=(ServerSocketLock &&other) noexcept;
    /** @brief Borrow the lock descriptor until release or destruction. */
    int get() const noexcept { return descriptor_.get(); }
    /** @brief Unlock before closing, even while inherited descriptor references remain. */
    void reset() noexcept;

  private:
    posix::OwnedFd descriptor_; ///< Open lock file, empty after release or move.
};

/** @brief Open one owner-only startup lock without following symlinks or accepting hard links. */
Result<ServerSocketLock> open_server_socket_lock(const std::string &path);
/** @brief Check the lock's owner, mode, link count, and current pathname without allocating. */
bool server_socket_lock_matches(int descriptor, const std::string &path) noexcept;
} // namespace tmux_cxx::connection
