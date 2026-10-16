#include "window/window_size.hpp"

#include "client/client.hpp"
#include "hook/server_hook_events.hpp"
#include "server/state.hpp"
#include "window/window_hooks.hpp"

namespace tmux_cxx {
bool valid_window_size(terminal::CellSize size) noexcept {
    return size.rows > 0 && size.columns > 0 && size.rows <= 512 && size.columns <= 512 &&
           static_cast<std::uint64_t>(size.rows) * size.columns <= 16384;
}

Result<std::optional<terminal::CellSize>>
LatestClientWindowSize::client_offer(Server &server, SessionId session,
                                     std::optional<ClientId> client) {
    if (!server.state_->sessions.contains(session))
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "session no longer exists"});
    Client *selected = nullptr;
    if (client) {
        const auto entry = server.state_->clients.find(*client);
        if (entry == server.state_->clients.end())
            return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client no longer exists"});
        if (!entry->second->stock_identification_complete)
            return std::unexpected(
                TmuxError{TmuxErrorCode::unsupported, "client identification is incomplete"});
        if (entry->second->terminal &&
            (!entry->second->stock_compatibility ||
             entry->second->stock_compatibility->mode != protocol::tmux::ConnectionMode::control))
            selected = entry->second.get();
    }
    if (!selected) {
        for (auto &[id, candidate] : server.state_->clients) {
            (void)id;
            if (candidate->session == session && candidate->terminal &&
                candidate->terminal->active() &&
                (!selected || candidate->revision > selected->revision))
                selected = candidate.get();
        }
    }
    if (!selected)
        return std::optional<terminal::CellSize>{};
    auto measured = selected->terminal->measure();
    if (!measured)
        return std::unexpected(measured.error());
    return std::optional{*measured};
}

Result<terminal::CellSize> LatestClientWindowSize::initial_size(Server &server, SessionId session,
                                                                std::optional<ClientId> client) {
    auto offered = client_offer(server, session, client);
    if (!offered)
        return std::unexpected(offered.error());
    return offered->value_or(terminal::CellSize{24, 80});
}

Result<void> LatestClientWindowSize::apply(Server &server, SessionId session_id,
                                           terminal::CellSize size) {
    const auto session = server.state_->sessions.find(session_id);
    if (session == server.state_->sessions.end()) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "session no longer exists"});
    }
    const auto link = server.state_->window_links.find(session->second.current);
    const auto window = link == server.state_->window_links.end()
                            ? server.state_->windows.end()
                            : server.state_->windows.find(link->second.window);
    if (window == server.state_->windows.end()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::not_found, "selected window no longer exists"});
    }
    return apply_to_window(server, window->first, size);
}

Result<void> LatestClientWindowSize::apply_to_window(Server &server, WindowId window_id,
                                                     terminal::CellSize size) {
    const auto window = server.state_->windows.find(window_id);
    if (window == server.state_->windows.end()) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "window no longer exists"});
    }
    auto candidate_layout = window->second.unzoomed_layout();
    const auto candidate_size = candidate_layout.resize(size);
    if (!candidate_size) {
        return std::unexpected(candidate_size.error());
    }
    if (window->second.size == *candidate_size) {
        return {};
    }
    std::optional<WindowZoom> candidate_zoom;
    if (window->second.zoom) {
        const auto pane = window->second.zoom->pane;
        candidate_zoom.emplace(WindowZoom{pane, std::move(candidate_layout)});
        candidate_layout = WindowLayout{pane, *candidate_size};
    }
    const auto previous_geometry = window->second.pane_geometries();
    const auto candidate_geometry = window_pane_geometries(candidate_layout, candidate_zoom);
    auto resized = server.state_->resize_pane_terminals(candidate_geometry, previous_geometry);
    if (!resized) {
        return std::unexpected(resized.error());
    }
    window->second.layout = std::move(candidate_layout);
    window->second.zoom = std::move(candidate_zoom);
    window->second.size = *candidate_size;
    window->second.revision = ++server.state_->revision;
    server.state_->commit_pane_copy_resizes(*resized);
    if (window->second.zoom) {
        // Preserve logical unzoom/rezoom notifications while committing final geometry once.
        ServerHookEvents::record(server, window_hooks::layout_changed, window_id);
        ServerHookEvents::record(server, window_hooks::layout_changed, window_id);
    }
    ServerHookEvents::record(server, window_hooks::layout_changed, window_id);
    ServerHookEvents::record(server, window_hooks::resized, window_id);
    for (auto &[client_id, client] : server.state_->clients) {
        (void)client_id;
        if (!client->session) {
            continue;
        }
        const auto client_session = server.state_->sessions.find(*client->session);
        if (client_session == server.state_->sessions.end()) {
            continue;
        }
        const auto client_link = server.state_->window_links.find(client_session->second.current);
        if (client_link != server.state_->window_links.end() &&
            client_link->second.window == window->second.id) {
            client->view.invalidate();
        }
    }
    return {};
}
} // namespace tmux_cxx
