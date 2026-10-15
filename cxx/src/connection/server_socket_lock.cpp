#include "connection/server_socket_lock.hpp"

#include "platform/posix/errno_error.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace tmux_cxx::connection {
bool server_socket_lock_matches(int descriptor, const std::string &path) noexcept {
    if (descriptor < 0 || path.empty() || path.find('\0') != std::string::npos)
        return false;
    struct stat opened{}, current{};
    return ::fstat(descriptor, &opened) == 0 && ::lstat(path.c_str(), &current) == 0 &&
           S_ISREG(opened.st_mode) && opened.st_uid == ::getuid() && opened.st_nlink == 1 &&
           (opened.st_mode & 0777) == 0600 && opened.st_dev == current.st_dev &&
           opened.st_ino == current.st_ino;
}

Result<posix::OwnedFd> open_server_socket_lock(const std::string &path) {
    if (path.empty() || path.find('\0') != std::string::npos)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "invalid server startup lock path"});
    posix::OwnedFd lock(::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600));
    if (lock.get() < 0)
        return std::unexpected(posix::errno_error("open server startup lock"));
    if (!server_socket_lock_matches(lock.get(), path))
        return std::unexpected(TmuxError{
            TmuxErrorCode::io, "server startup lock must retain one owned mode-0600 file"});
    return lock;
}
} // namespace tmux_cxx::connection
