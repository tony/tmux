#include "connection/stock_command_transport.hpp"

#include "connection/stock_client_transport.hpp"
#include "protocol/tmux/stock_command_exchange.hpp"

#include <array>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

namespace tmux_cxx::connection {
namespace {
using Clock = std::chrono::steady_clock; ///< Monotonic complete-command deadline.
using protocol::tmux::StockClientDescriptor;
using protocol::tmux::StockClientIdentification;
using protocol::tmux::StockCommandExchange;
constexpr auto stock_command_timeout = std::chrono::milliseconds(900); ///< Complete exchange bound.

/** @brief Open one local null descriptor for command-mode stock identification. */
Result<posix::OwnedFd> open_null_descriptor(int flags) {
    posix::OwnedFd descriptor(::open("/dev/null", flags | O_CLOEXEC));
    if (descriptor.get() < 0) {
        return std::unexpected(TmuxError{
            TmuxErrorCode::io, std::string("open command descriptor: ") + std::strerror(errno)});
    }
    return descriptor;
}

} // namespace

Result<StockCommandResult>
exchange_stock_command(const protocol::tmux::TmuxProtocolProfile &profile,
                       std::string_view working_directory, std::span<const std::string> arguments,
                       StockCommandSocketOpener open_socket) {
    if (working_directory.empty() || working_directory.find('\0') != working_directory.npos ||
        !open_socket)
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "stock command requires a directory and socket opener"});
    const auto deadline = Clock::now() + stock_command_timeout;
    auto standard_input = open_null_descriptor(O_RDONLY);
    if (!standard_input) {
        return std::unexpected(standard_input.error());
    }
    auto standard_output = open_null_descriptor(O_WRONLY);
    if (!standard_output) {
        return std::unexpected(standard_output.error());
    }

    StockCommandExchange command_exchange(profile);
    StockClientIdentification identification;
    identification.terminal_type = "dumb";
    identification.working_directory = working_directory;
    identification.process_id = static_cast<std::uint32_t>(::getpid());
    identification.environment = {"TERM=dumb"};
    auto outbound_frames = command_exchange.begin_command(identification, arguments);
    if (!outbound_frames) {
        return std::unexpected(outbound_frames.error());
    }
    auto socket_fd = open_socket(deadline);
    if (!socket_fd)
        return std::unexpected(socket_fd.error());
    for (const auto &frame : *outbound_frames) {
        int descriptor = -1;
        if (frame.descriptor == StockClientDescriptor::standard_input) {
            descriptor = standard_input->get();
        } else if (frame.descriptor == StockClientDescriptor::standard_output) {
            descriptor = standard_output->get();
        }
        if (auto sent =
                connection::send_stock_client_frame(socket_fd->get(), frame, descriptor, deadline);
            !sent) {
            return std::unexpected(sent.error());
        }
    }

    std::array<std::uint8_t, 8192> receive_chunk{};
    for (;;) {
        if (auto ready = connection::await_stock_socket(socket_fd->get(), POLLIN, deadline);
            !ready) {
            return std::unexpected(ready.error());
        }
        const auto received_bytes =
            ::recv(socket_fd->get(), receive_chunk.data(), receive_chunk.size(), 0);
        if (received_bytes == 0) {
            return std::unexpected(
                TmuxError{TmuxErrorCode::closed, "stock server closed before command completion"});
        }
        if (received_bytes < 0 && (errno == EINTR || errno == EAGAIN)) {
            continue;
        }
        if (received_bytes < 0) {
            return std::unexpected(TmuxError{TmuxErrorCode::io, std::string("stock server read: ") +
                                                                    std::strerror(errno)});
        }
        auto traffic_outcome = command_exchange.receive_server_traffic(
            std::span(receive_chunk).first(static_cast<std::size_t>(received_bytes)));
        if (!traffic_outcome) {
            return std::unexpected(traffic_outcome.error());
        }
        for (const auto &frame : traffic_outcome->client_replies) {
            if (auto sent =
                    connection::send_stock_client_frame(socket_fd->get(), frame, -1, deadline);
                !sent) {
                return std::unexpected(sent.error());
            }
        }
        if (traffic_outcome->completed_command) {
            return std::move(*traffic_outcome->completed_command);
        }
    }
}

} // namespace tmux_cxx::connection
