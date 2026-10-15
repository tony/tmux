#include <tmux_cxx/client/operations/detach_client.hpp>

#include "client/client.hpp"
#include "client/stock_client_lifecycle.hpp"
#include "protocol/native/framing.hpp"

#include <tmux_cxx/server/server.hpp>

namespace tmux_cxx {
Result<ClientSnapshot> Server::detach_client(ClientId client) {
    return StockClientLifecycle::depart(*this, client, ClientDeparture::detached);
}

DetachClient::Request DetachClient::read(protocol::native::NativePayloadReader &reader) {
    return {ClientId{reader.u64()}};
}

Result<DetachClient::Response> DetachClient::execute(Server &server, Request request) {
    return server.detach_client(request.client);
}

protocol::native::OperationReply DetachClient::write(Response response) {
    protocol::native::NativePayloadWriter reply;
    reply.client(response);
    return std::move(reply.bytes);
}
} // namespace tmux_cxx
