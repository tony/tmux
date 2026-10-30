#include "client/operations/request_client_detach.hpp"

#include "client/client.hpp"
#include "server/state.hpp"

namespace tmux_cxx {
Result<RequestClientDetach::Response> RequestClientDetach::execute(Server &server,
                                                                   Request request) {
    const auto entry = server.state_->clients.find(request.client);
    if (entry == server.state_->clients.end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client no longer exists"});
    auto &client = *entry->second;
    if (client.detach_requested_from)
        return {};
    if (!client.session)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "client is not attached to a session"});
    const auto session = server.state_->sessions.find(*client.session);
    if (session == server.state_->sessions.end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "session no longer exists"});
    client.detach_requested_from = session->second.name;
    client.revision = ++server.state_->revision;
    return {};
}
} // namespace tmux_cxx
