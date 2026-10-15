#include <tmux_cxx/connection/stock_server_connection.hpp>

#include "connection/stock_client_transport.hpp"
#include "connection/stock_command_transport.hpp"
#include "connection/stock_server_operation_catalog.hpp"

#include <tmux_cxx/protocol/tmux/compatibility_policy.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <stdexcept>

namespace tmux_cxx {
namespace {
using protocol::tmux::TmuxProtocolProfile;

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
        auto version_result = exchange_operation_command(version_query);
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
    /** @brief Open only the selected existing stock endpoint within this command's deadline. */
    auto open_socket = [this](std::chrono::steady_clock::time_point deadline) {
        return connection::connect_stock_server(endpoint_->socket_path, deadline);
    };
    return connection::exchange_stock_command(*endpoint_->profile, endpoint_->working_directory,
                                              arguments, std::move(open_socket));
}

void StockServerConnection::close() {
    if (endpoint_) {
        endpoint_->closed = true;
    }
}
} // namespace tmux_cxx
