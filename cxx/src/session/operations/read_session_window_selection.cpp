#include <tmux_cxx/session/operations/read_session_window_selection.hpp>

#include "protocol/native/framing.hpp"
#include "server/state.hpp"

namespace tmux_cxx {
Result<SessionWindowSelectionSnapshot>
Server::session_window_selection(SessionId session_id) const {
    const auto found = state_->sessions.find(session_id);
    if (found == state_->sessions.end()) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "session no longer exists"});
    }
    const auto &session = found->second;
    return SessionWindowSelectionSnapshot{state_->server_instance, session.id, session.current,
                                          session.previous_windows.empty()
                                              ? std::nullopt
                                              : std::optional{session.previous_windows.front()},
                                          session.revision};
}
ReadSessionWindowSelection::Request
ReadSessionWindowSelection::read(protocol::native::NativePayloadReader &reader) {
    return {SessionId{reader.u64()}};
}
Result<ReadSessionWindowSelection::Response> ReadSessionWindowSelection::execute(Server &server,
                                                                                 Request request) {
    return server.session_window_selection(request.session);
}
protocol::native::OperationReply ReadSessionWindowSelection::write(Response response) {
    protocol::native::NativePayloadWriter writer;
    writer.string(response.server_instance);
    writer.u64(response.session.value);
    writer.u64(response.current_link.value);
    writer.u16(response.previous_link ? 1 : 0);
    if (response.previous_link)
        writer.u64(response.previous_link->value);
    writer.u64(response.revision);
    return std::move(writer.bytes);
}
} // namespace tmux_cxx
