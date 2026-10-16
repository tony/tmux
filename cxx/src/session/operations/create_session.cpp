#include <tmux_cxx/session/operations/create_session.hpp>

#include "hook/server_hook_events.hpp"
#include "protocol/native/framing.hpp"
#include "server/state.hpp"
#include "session/session_activity.hpp"
#include "session/session_hooks.hpp"

namespace tmux_cxx {
Result<SessionSnapshot> Server::create_session(std::optional<std::string> name, std::string command,
                                               terminal::CellSize initial_size) {
    if ((name && !valid_session_name(*name)) || command.empty() ||
        command.find('\0') != command.npos || initial_size.rows == 0 || initial_size.columns == 0 ||
        initial_size.rows > 512 || initial_size.columns > 512 ||
        static_cast<std::uint64_t>(initial_size.rows) * initial_size.columns > 16384) {
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "invalid session name, command, or geometry"});
    }
    if (name) {
        for (const auto &[existing_session_id, session] : state_->sessions) {
            (void)existing_session_id;
            if (session.name == *name)
                return std::unexpected(
                    TmuxError{TmuxErrorCode::duplicate_name, "session name already exists"});
        }
    }
    SessionId session_id{};
    std::string selected_name;
    for (;;) {
        const auto ordinal = state_->next_session_name_ordinal++;
        session_id = SessionId{state_->next_session_identity++};
        selected_name = name ? std::move(*name) : std::to_string(ordinal);
        bool collision = false;
        if (!name) {
            for (const auto &[id, session] : state_->sessions) {
                (void)id;
                if (session.name == selected_name) {
                    collision = true;
                    break;
                }
            }
        }
        if (!collision)
            break;
    }
    const WindowId window_id{state_->next_window_identity++};
    const WindowLinkId link_id{state_->next_window_link_identity++};
    const PaneId pane_id{state_->next_pane_identity++};
    if (auto spawned_pane = spawn_pane(pane_id, window_id, initial_size, command); !spawned_pane) {
        return std::unexpected(spawned_pane.error());
    }
    const auto revision = ++state_->revision;
    state_->windows.emplace(window_id, Window{window_id,
                                              selected_name,
                                              WindowLayout{pane_id, initial_size},
                                              pane_id,
                                              {pane_id},
                                              {link_id},
                                              initial_size,
                                              WindowSizePolicy::latest,
                                              revision});
    state_->window_links.emplace(link_id, WindowLink{link_id, session_id, window_id, 0, revision});
    const auto session_entry =
        state_->sessions
            .emplace(
                session_id,
                Session{
                    session_id, std::move(selected_name), {{0, link_id}}, link_id, {}, revision})
            .first;
    SessionActivity::record(*this, session_id);
    auto snapshot = state_->session_snapshot(session_entry->second);
    state_->session_event_journal.append(SessionCreatedEvent{snapshot});
    ServerHookEvents::record(*this, session_hooks::created, session_id, snapshot.name);
    return snapshot;
}

CreateSession::Request CreateSession::read(protocol::native::NativePayloadReader &reader) {
    return {reader.string(), reader.string()};
}

Result<CreateSession::Response> CreateSession::execute(Server &server, Request request) {
    return server.create_session(std::move(request.name), std::move(request.command),
                                 request.initial_size);
}

protocol::native::OperationReply CreateSession::write(Response response) {
    protocol::native::NativePayloadWriter reply;
    reply.session(response);
    return std::move(reply.bytes);
}
} // namespace tmux_cxx
