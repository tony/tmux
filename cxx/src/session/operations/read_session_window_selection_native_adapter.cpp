#include "connection/native_server_channel.hpp"
#include <tmux_cxx/session/operations/read_session_window_selection.hpp>

#include <stdexcept>

namespace tmux_cxx {
Result<SessionWindowSelectionSnapshot>
ServerConnection::session_window_selection(SessionId session) {
    protocol::native::NativePayloadWriter arguments;
    arguments.u64(session.value);
    auto reply = invoke_operation(ReadSessionWindowSelection::description, std::move(arguments));
    if (!reply)
        return std::unexpected(reply.error());
    try {
        protocol::native::NativePayloadReader reader(*reply);
        SessionWindowSelectionSnapshot snapshot{reader.string(), SessionId{reader.u64()},
                                                WindowLinkId{reader.u64()}, std::nullopt, 0};
        const auto previous = reader.u16();
        if (previous > 1)
            throw std::invalid_argument("invalid previous membership presence flag");
        if (previous)
            snapshot.previous_link = WindowLinkId{reader.u64()};
        snapshot.revision = reader.u64();
        reader.require_end();
        if (snapshot.server_instance != channel_->observed_server_instance() ||
            snapshot.session != session || session.value == 0 || snapshot.current_link.value == 0 ||
            snapshot.revision == 0 ||
            (snapshot.previous_link && (snapshot.previous_link->value == 0 ||
                                        *snapshot.previous_link == snapshot.current_link))) {
            throw std::invalid_argument("invalid session selection owner, identity, or revision");
        }
        return snapshot;
    } catch (const std::invalid_argument &error) {
        return std::unexpected(channel_->operation_error(ReadSessionWindowSelection::description,
                                                         TmuxErrorCode::protocol, error.what()));
    }
}
} // namespace tmux_cxx
