#include "connection/stock_client_transport.hpp"

#include <array>
#include <cerrno>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>

namespace tmux_cxx::connection {
using Clock = std::chrono::steady_clock; ///< Caller-owned monotonic exchange deadlines.
using protocol::tmux::StockClientDescriptor;

Result<void> await_stock_socket(int descriptor, short events,
                                std::chrono::steady_clock::time_point deadline) {
    for (;;) {
        const auto remaining_ms =
            std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count();
        if (remaining_ms <= 0) {
            return std::unexpected(
                TmuxError{TmuxErrorCode::timeout, "stock server command timed out"});
        }
        pollfd poll_request{descriptor, events, 0};
        const auto poll_result = ::poll(&poll_request, 1, static_cast<int>(remaining_ms));
        if (poll_result > 0 && (poll_request.revents & events) != 0) {
            return {};
        }
        if (poll_result > 0) {
            return std::unexpected(
                TmuxError{TmuxErrorCode::closed, "stock server connection closed"});
        }
        if (poll_result == 0) {
            return std::unexpected(
                TmuxError{TmuxErrorCode::timeout, "stock server command timed out"});
        }
        if (errno != EINTR) {
            return std::unexpected(TmuxError{TmuxErrorCode::io, std::string("stock server poll: ") +
                                                                    std::strerror(errno)});
        }
    }
}

Result<StockServerConnectAttempt>
try_connect_stock_server(std::string_view socket_path,
                         std::chrono::steady_clock::time_point deadline) {
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if (socket_path.empty() || socket_path.size() >= sizeof(address.sun_path) ||
        socket_path.find('\0') != std::string_view::npos) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "invalid stock server socket path"});
    }
    std::memcpy(address.sun_path, socket_path.data(), socket_path.size());
    posix::OwnedFd socket_fd(::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0));
    if (socket_fd.get() < 0) {
        return std::unexpected(TmuxError{TmuxErrorCode::io, std::string("stock server socket: ") +
                                                                std::strerror(errno)});
    }
    if (::connect(socket_fd.get(), reinterpret_cast<const sockaddr *>(&address), sizeof(address)) ==
        0) {
        return StockServerConnectAttempt{std::move(socket_fd)};
    }
    if (errno != EINPROGRESS) {
        if (errno == ENOENT)
            return StockServerConnectAttempt{AbsentServerSocket::missing};
        if (errno == ECONNREFUSED)
            return StockServerConnectAttempt{AbsentServerSocket::refused};
        return std::unexpected(TmuxError{TmuxErrorCode::io, std::string("stock server connect: ") +
                                                                std::strerror(errno)});
    }
    if (auto ready = await_stock_socket(socket_fd.get(), POLLOUT, deadline); !ready) {
        return std::unexpected(ready.error());
    }
    int socket_error = 0;
    socklen_t error_size = sizeof(socket_error);
    if (::getsockopt(socket_fd.get(), SOL_SOCKET, SO_ERROR, &socket_error, &error_size) < 0 ||
        socket_error != 0) {
        const auto error_code = socket_error == 0 ? errno : socket_error;
        if (error_code == ENOENT)
            return StockServerConnectAttempt{AbsentServerSocket::missing};
        if (error_code == ECONNREFUSED)
            return StockServerConnectAttempt{AbsentServerSocket::refused};
        return std::unexpected(TmuxError{TmuxErrorCode::io, std::string("stock server connect: ") +
                                                                std::strerror(error_code)});
    }
    return StockServerConnectAttempt{std::move(socket_fd)};
}

Result<posix::OwnedFd> connect_stock_server(std::string_view socket_path,
                                            std::chrono::steady_clock::time_point deadline) {
    auto attempted = try_connect_stock_server(socket_path, deadline);
    if (!attempted)
        return std::unexpected(attempted.error());
    if (auto *connected = std::get_if<posix::OwnedFd>(&*attempted))
        return std::move(*connected);
    const auto error_number =
        std::get<AbsentServerSocket>(*attempted) == AbsentServerSocket::missing ? ENOENT
                                                                                : ECONNREFUSED;
    return std::unexpected(TmuxError{TmuxErrorCode::io, std::string("stock server connect: ") +
                                                            std::strerror(error_number)});
}

Result<bool> advance_stock_client_frame(int socket_fd,
                                        const protocol::tmux::StockClientFrame &frame,
                                        int passed_descriptor, StockClientWriteProgress &progress) {
    if (progress.bytes_sent > frame.bytes.size() ||
        (frame.descriptor != StockClientDescriptor::none && passed_descriptor < 0)) {
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "invalid stock client write progress or descriptor"});
    }
    if (progress.bytes_sent == frame.bytes.size()) {
        return true;
    }
    ssize_t written_bytes;
    if (frame.descriptor != StockClientDescriptor::none && !progress.descriptor_sent) {
        iovec payload_vector{const_cast<std::uint8_t *>(frame.bytes.data() + progress.bytes_sent),
                             frame.bytes.size() - progress.bytes_sent};
        alignas(cmsghdr) std::array<unsigned char, CMSG_SPACE(sizeof(int))> control{};
        msghdr message{};
        message.msg_iov = &payload_vector;
        message.msg_iovlen = 1;
        message.msg_control = control.data();
        message.msg_controllen = control.size();
        auto *header = CMSG_FIRSTHDR(&message);
        header->cmsg_level = SOL_SOCKET;
        header->cmsg_type = SCM_RIGHTS;
        header->cmsg_len = CMSG_LEN(sizeof(int));
        std::memcpy(CMSG_DATA(header), &passed_descriptor, sizeof(passed_descriptor));
        written_bytes = ::sendmsg(socket_fd, &message, MSG_NOSIGNAL);
    } else {
        written_bytes = ::send(socket_fd, frame.bytes.data() + progress.bytes_sent,
                               frame.bytes.size() - progress.bytes_sent, MSG_NOSIGNAL);
    }
    if (written_bytes > 0) {
        progress.bytes_sent += static_cast<std::size_t>(written_bytes);
        if (frame.descriptor != StockClientDescriptor::none) {
            progress.descriptor_sent = true;
        }
        return progress.bytes_sent == frame.bytes.size();
    }
    if (written_bytes < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) {
        return false;
    }
    const auto error_number = written_bytes == 0 ? EPIPE : errno;
    return std::unexpected(TmuxError{TmuxErrorCode::io, std::string("stock server write: ") +
                                                            std::strerror(error_number)});
}

Result<void> send_stock_client_frame(int socket_fd, const protocol::tmux::StockClientFrame &frame,
                                     int passed_descriptor,
                                     std::chrono::steady_clock::time_point deadline) {
    StockClientWriteProgress progress;
    for (;;) {
        if (auto ready = await_stock_socket(socket_fd, POLLOUT, deadline); !ready) {
            return ready;
        }
        auto complete = advance_stock_client_frame(socket_fd, frame, passed_descriptor, progress);
        if (!complete) {
            return std::unexpected(complete.error());
        }
        if (*complete) {
            return {};
        }
    }
}
} // namespace tmux_cxx::connection
