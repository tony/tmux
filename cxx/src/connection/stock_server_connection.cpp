#include <tmux_cxx/connection/stock_server_connection.hpp>

#include "connection/stock_client_transport.hpp"
#include "connection/stock_server_operation_catalog.hpp"
#include "platform/posix/owned_fd.hpp"
#include "protocol/tmux/stock_command_exchange.hpp"

#include <tmux_cxx/protocol/tmux/compatibility_policy.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <stdexcept>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace tmux_cxx {
namespace {
using Clock = std::chrono::steady_clock; ///< Monotonic stock command deadlines.
using protocol::tmux::StockClientDescriptor;
using protocol::tmux::StockClientFrame;
using protocol::tmux::StockClientIdentification;
using protocol::tmux::StockCommandExchange;
using protocol::tmux::TmuxProtocolProfile;
constexpr auto stock_command_timeout =
    std::chrono::milliseconds(900); ///< Whole stock command exchange bound.

/** @brief Resolve only the two built-in profiles whose catalogs have stable storage. */
const TmuxProtocolProfile *declared_profile(const TmuxProtocolProfile &profile) {
    for (const auto *candidate :
         {&protocol::tmux::legacy_profile, &protocol::tmux::modern_profile}) {
        if (profile.name == candidate->name && profile.layout == candidate->layout &&
            profile.protocol_version == candidate->protocol_version &&
            profile.descriptor_marker == candidate->descriptor_marker) {
            return candidate;
        }
    }
    return nullptr;
}

/** @brief Open one local null descriptor for command-mode stock identification. */
Result<posix::OwnedFd> open_null_descriptor(int flags) {
    posix::OwnedFd descriptor(::open("/dev/null", flags | O_CLOEXEC));
    if (descriptor.get() < 0) {
        return std::unexpected(TmuxError{
            TmuxErrorCode::io, std::string("open command descriptor: ") + std::strerror(errno)});
    }
    return descriptor;
}

/** @brief Execute one stock command over a new role-specific client connection. */
Result<StockCommandResult> exchange_stock_command(std::string_view socket_path,
                                                  const TmuxProtocolProfile &profile,
                                                  std::string_view working_directory,
                                                  std::span<const std::string> arguments) {
    const auto deadline = Clock::now() + stock_command_timeout;
    auto socket_fd = connection::connect_stock_server(socket_path, deadline);
    if (!socket_fd) {
        return std::unexpected(socket_fd.error());
    }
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

/** @brief Convert a bounded server-reported version line into release evidence. */
Result<std::string> read_server_release(const StockCommandResult &command_result) {
    if (command_result.exit_status != 0 || !command_result.standard_error.empty() ||
        command_result.standard_output.size() > 64) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::unsupported, "stock server version query failed"});
    }
    std::string release(command_result.standard_output.begin(),
                        command_result.standard_output.end());
    while (!release.empty() && (release.back() == '\n' || release.back() == '\r')) {
        release.pop_back();
    }
    const bool valid =
        !release.empty() && std::ranges::all_of(release,
                                                /** @brief Admit bounded tmux release characters. */
                                                [](unsigned char character) {
                                                    return std::isalnum(character) != 0 ||
                                                           character == '.' || character == '-' ||
                                                           character == '_';
                                                });
    if (!valid) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::protocol, "stock server returned an invalid release"});
    }
    return release;
}
} // namespace

/** @brief Retain caller-selected endpoint policy and verified release evidence. */
struct StockServerConnection::StockServerEndpoint {
    std::string socket_path;            ///< Stock server socket selected by the caller.
    const TmuxProtocolProfile *profile; ///< Canonical static profile declaration.
    std::string working_directory;      ///< Explicit command identification directory.
    detail::StockServerOperationCatalog
        operation_catalog; ///< Frozen entity-owned reverse-adapter declarations.
    std::optional<protocol::tmux::StockConnectionCompatibility>
        compatibility_report; ///< Server-reported release and effective support.
    bool closed = false;      ///< No further connection attempts are admitted.
};

StockServerConnection::StockServerConnection(std::string socket_path,
                                             const protocol::tmux::TmuxProtocolProfile &profile,
                                             std::string working_directory) {
    const auto *selected_profile = declared_profile(profile);
    if (selected_profile == nullptr || working_directory.empty() ||
        working_directory.find('\0') != std::string::npos) {
        throw std::invalid_argument("undeclared stock profile or working directory");
    }
    auto operation_catalog = detail::build_stock_server_operation_catalog();
    if (!operation_catalog) {
        throw std::logic_error(operation_catalog.error().message);
    }
    endpoint_ = std::make_unique<StockServerEndpoint>(
        std::move(socket_path), selected_profile, std::move(working_directory),
        std::move(*operation_catalog), std::nullopt, false);
}

StockServerConnection::~StockServerConnection() = default;
StockServerConnection::StockServerConnection(StockServerConnection &&) noexcept = default;
StockServerConnection &
StockServerConnection::operator=(StockServerConnection &&) noexcept = default;

Result<protocol::tmux::StockConnectionCompatibility>
StockServerConnection::connection_compatibility() {
    if (!endpoint_ || endpoint_->closed) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::closed, "stock server connection is closed"});
    }
    if (!endpoint_->compatibility_report) {
        const std::vector<std::string> version_query{"display-message", "-p", "#{version}"};
        auto version_result = exchange_stock_command(endpoint_->socket_path, *endpoint_->profile,
                                                     endpoint_->working_directory, version_query);
        if (!version_result) {
            return std::unexpected(version_result.error());
        }
        auto release = read_server_release(*version_result);
        if (!release) {
            return std::unexpected(release.error());
        }
        endpoint_->compatibility_report =
            protocol::tmux::TmuxCompatibilityPolicy{}.assess_stock_server(
                *endpoint_->profile, *release, protocol::tmux::ConnectionMode::command);
        if (endpoint_->compatibility_report->support !=
            protocol::tmux::CapabilitySupport::unsupported) {
            endpoint_->compatibility_report->commands =
                endpoint_->operation_catalog.commands(endpoint_->compatibility_report->mode);
        }
    }
    return *endpoint_->compatibility_report;
}

Result<StockCommandResult>
StockServerConnection::exchange_operation_command(std::span<const std::string> arguments) {
    if (!endpoint_ || endpoint_->closed) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::closed, "stock server connection is closed"});
    }
    if (arguments.empty()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "explicit stock command required"});
    }
    return exchange_stock_command(endpoint_->socket_path, *endpoint_->profile,
                                  endpoint_->working_directory, arguments);
}

void StockServerConnection::close() {
    if (endpoint_) {
        endpoint_->closed = true;
    }
}
} // namespace tmux_cxx
