#include <tmux_cxx/window/operations/create_window.hpp>

#include "protocol/native/framing.hpp"
#include "server/state.hpp"
#include "window/window_name.hpp"
#include "window/window_size.hpp"

#include <limits>

namespace tmux_cxx {
Result<WindowLinkSnapshot> Server::create_window(SessionId session_id,
                                                 std::optional<std::uint32_t> index,
                                                 std::optional<std::string> name,
                                                 std::string command,
                                                 std::optional<terminal::CellSize> initial_size) {
    const auto session = state_->sessions.find(session_id);
    if (session == state_->sessions.end()) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "session no longer exists"});
    }
    if ((index && *index > static_cast<std::uint32_t>(std::numeric_limits<int>::max())) ||
        (name && !valid_window_name(*name)) || command.empty() ||
        command.find('\0') != command.npos || (initial_size && !valid_window_size(*initial_size))) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "invalid window index, name, or command"});
    }
    if (index && session->second.windows.contains(*index)) {
        return std::unexpected(TmuxError{TmuxErrorCode::duplicate_index,
                                         "window index already exists in this session"});
    }
    auto selected_index = index.value_or(0);
    if (!index) {
        for (const auto &[used_index, membership] : session->second.windows) {
            (void)membership;
            if (used_index != selected_index)
                break;
            if (selected_index == static_cast<std::uint32_t>(std::numeric_limits<int>::max()))
                return std::unexpected(
                    TmuxError{TmuxErrorCode::backpressure, "session window indices are exhausted"});
            ++selected_index;
        }
    }
    if (!name) {
        auto derived = default_window_name(command);
        if (!derived)
            return std::unexpected(derived.error());
        name = std::move(*derived);
    }
    if (!initial_size) {
        auto offered = LatestClientWindowSize::initial_size(*this, session_id);
        if (!offered)
            return std::unexpected(offered.error());
        initial_size = *offered;
    }
    const auto size = *initial_size;
    const WindowId window_id{state_->next_window_identity++};
    const WindowLinkId link_id{state_->next_window_link_identity++};
    const PaneId pane_id{state_->next_pane_identity++};
    if (auto spawned = spawn_pane(pane_id, window_id, size, command); !spawned) {
        return std::unexpected(spawned.error());
    }
    const auto revision = ++state_->revision;
    state_->windows.emplace(window_id, Window{window_id,
                                              std::move(*name),
                                              WindowLayout{pane_id, size},
                                              pane_id,
                                              {pane_id},
                                              {link_id},
                                              size,
                                              WindowSizePolicy::latest,
                                              revision});
    const auto link =
        state_->window_links
            .emplace(link_id, WindowLink{link_id, session_id, window_id, selected_index, revision})
            .first;
    session->second.windows.emplace(selected_index, link_id);
    session->second.revision = revision;
    return state_->window_link_snapshot(link->second);
}

CreateWindow::Request CreateWindow::read(protocol::native::NativePayloadReader &reader) {
    return {SessionId{reader.u64()}, reader.u32(), reader.string(), reader.string()};
}
Result<CreateWindow::Response> CreateWindow::execute(Server &server, Request request) {
    return server.create_window(request.session, request.index, std::move(request.name),
                                std::move(request.command), request.initial_size);
}
protocol::native::OperationReply CreateWindow::write(Response response) {
    protocol::native::NativePayloadWriter reply;
    reply.window_link(response);
    return std::move(reply.bytes);
}
} // namespace tmux_cxx
