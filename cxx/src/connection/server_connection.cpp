#include "connection/native_server_channel.hpp"

#include <stdexcept>

namespace tmux_cxx {
ServerConnection::ServerConnection(std::string socket_path)
    : channel_(std::make_shared<NativeServerChannel>(std::move(socket_path))) {}
ServerConnection::ServerConnection(std::shared_ptr<NativeServerChannel> channel,
                                   std::shared_ptr<NativeRequestScope> scope)
    : channel_(std::move(channel)), request_scope_(std::move(scope)) {}
ServerConnection::~ServerConnection() = default;

std::unique_ptr<ServerConnection>
ServerConnection::scoped_request(std::shared_ptr<NativeRequestScope> scope) const {
    if (!scope) {
        throw std::invalid_argument("native request scope must not be null");
    }
    return std::unique_ptr<ServerConnection>{new ServerConnection(channel_, std::move(scope))};
}

std::string ServerConnection::observed_server_instance() {
    return channel_->observed_server_instance();
}

Result<protocol::Bytes>
ServerConnection::invoke_operation(protocol::native::OperationDescription operation,
                                   protocol::native::NativePayloadWriter arguments,
                                   std::stop_token stop_token,
                                   std::uint64_t additional_capabilities) {
    return channel_->invoke_operation(operation, std::move(arguments), stop_token,
                                      additional_capabilities, request_scope_.get());
}

void ServerConnection::close() {
    if (request_scope_) {
        request_scope_->cancel();
    } else {
        channel_->request_admission_closed.store(true);
    }
}
} // namespace tmux_cxx
