#include <tmux_cxx/server/server.hpp>

#include "client/client.hpp"
#include "hook/server_hook_events.hpp"
#include "pane/pane.hpp"
#include "pane/pane_hooks.hpp"
#include "server/state.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <iomanip>
#include <poll.h>
#include <sstream>
#include <sys/random.h>
#include <unistd.h>

namespace tmux_cxx {

Server::State::State(ServerApiCatalogs catalogs)
    : api_catalogs(std::move(catalogs)), key_tables(api_catalogs.default_key_bindings) {}
Server::State::~State() = default;

ServerKeyTables &ServerKeyTables::borrow(Server &server) noexcept {
    return server.state_->key_tables;
}
const ServerKeyTables &ServerKeyTables::borrow(const Server &server) noexcept {
    return server.state_->key_tables;
}

Server::Server() {
    auto catalogs = build_server_api_catalogs();
    if (!catalogs)
        throw std::runtime_error(catalogs.error().operation + ": " + catalogs.error().message);
    state_ = std::make_unique<State>(std::move(*catalogs));
    std::array<unsigned char, 16> identity_bytes{};
    if (::getrandom(identity_bytes.data(), identity_bytes.size(), 0) !=
        static_cast<ssize_t>(identity_bytes.size())) {
        throw std::runtime_error("cannot establish server instance identity");
    }
    std::ostringstream identity;
    for (auto byte : identity_bytes) {
        identity << std::hex << std::setfill('0') << std::setw(2) << static_cast<unsigned>(byte);
    }
    state_->server_instance = identity.str();
}
Server::~Server() {
    if (!state_->shutdown_attempted) {
        (void)shutdown();
    }
}
const std::string &Server::server_instance() const { return state_->server_instance; }

SessionSnapshot Server::State::session_snapshot(const Session &session) const {
    const auto &link = window_links.at(session.current);
    const auto &window = windows.at(link.window);
    return {session.id,    window.id,    link.id,
            window.active, session.name, std::max(session.revision, window.revision)};
}

WindowLinkSnapshot Server::State::window_link_snapshot(const WindowLink &link) const {
    return {link.id, link.session, link.window, link.index, link.revision};
}

ClientSnapshot Server::State::client_snapshot(const Client &client) const {
    const auto size = client.terminal ? client.terminal->size() : terminal::CellSize{};
    return {client.id,
            client.session,
            client.detached_from,
            client.stock_identification_complete,
            client.terminal != nullptr,
            size.rows,
            size.columns,
            client.revision};
}

PaneSnapshot Server::State::pane_snapshot(const Window &window,
                                          const PaneGeometry &geometry) const {
    return {geometry.pane,
            window.id,
            geometry.top,
            geometry.left,
            geometry.size.rows,
            geometry.size.columns,
            geometry.pane == window.active,
            window.revision};
}

void Server::remove_window_link(WindowLinkId window_link_id) {
    const auto window_link = state_->window_links.at(window_link_id);
    auto &session = state_->sessions.at(window_link.session);
    auto &window = state_->windows.at(window_link.window);
    session.windows.erase(window_link.index);
    std::erase(session.previous_windows, window_link_id);
    if (session.current == window_link_id) {
        if (!session.previous_windows.empty()) {
            session.current = session.previous_windows.front();
            session.previous_windows.erase(session.previous_windows.begin());
        } else {
            session.current =
                session.windows.empty() ? WindowLinkId{} : session.windows.begin()->second;
        }
    }
    session.revision = ++state_->revision;
    window.links.erase(window_link_id);
    state_->window_links.erase(window_link_id);
    if (window.links.empty()) {
        for (const auto pane : window.pane_order) {
            retire_pane(pane);
        }
        state_->windows.erase(window_link.window);
    }
}
void Server::retire_pane(PaneId pane_id) {
    const auto pane = state_->panes.find(pane_id);
    if (pane != state_->panes.end() && pane->second->cancel_copy_mode())
        ServerHookEvents::record(*this, pane_hooks::mode_changed, pane_id);
    auto pane_program = state_->pane_programs.find(pane_id);
    if (pane_program != state_->pane_programs.end()) {
        pane_program->second.stop();
        if (pane_program->second.reaped()) {
            state_->pane_programs.erase(pane_program);
        }
    }
    state_->panes.erase(pane_id);
}

void Server::reap_pane_programs() {
    const auto now = PaneProgram::Clock::now();
    for (auto pane_program = state_->pane_programs.begin();
         pane_program != state_->pane_programs.end();) {
        pane_program->second.advance_reaping(now);
        if (pane_program->second.reaped() && !state_->panes.contains(pane_program->first)) {
            pane_program = state_->pane_programs.erase(pane_program);
        } else {
            ++pane_program;
        }
    }
}
std::vector<int> Server::pane_program_readiness_descriptors() const {
    std::vector<int> readiness_descriptors;
    for (const auto &[pane_id, program] : state_->pane_programs) {
        (void)pane_id;
        if (program.readiness_descriptor() >= 0) {
            readiness_descriptors.push_back(program.readiness_descriptor());
        }
    }
    return readiness_descriptors;
}
std::optional<PaneProgram::Clock::time_point> Server::next_pane_program_deadline() const {
    std::optional<PaneProgram::Clock::time_point> deadline;
    for (const auto &[pane_id, program] : state_->pane_programs) {
        (void)pane_id;
        if (program.termination_deadline() &&
            (!deadline || *program.termination_deadline() < *deadline)) {
            deadline = program.termination_deadline();
        }
    }
    return deadline;
}
Result<void> Server::shutdown() {
    state_->shutdown_attempted = true;
    state_->wait_channel_store.close();
    const auto shutdown_deadline = PaneProgram::Clock::now() + std::chrono::milliseconds(700);
    for (auto &[pane_id, program] : state_->pane_programs) {
        (void)pane_id;
        program.stop();
    }
    state_->clients.clear();
    state_->command_queue.clear();
    state_->source_file_reader.close();
    state_->paste_buffer_store.clear();
    state_->panes.clear();
    state_->window_links.clear();
    state_->windows.clear();
    state_->sessions.clear();
    for (;;) {
        reap_pane_programs();
        state_->source_file_reader.advance();
        if (state_->pane_programs.empty() && state_->source_file_reader.drained()) {
            return {};
        }
        const auto now = PaneProgram::Clock::now();
        if (now >= shutdown_deadline) {
            return std::unexpected(TmuxError{TmuxErrorCode::timeout,
                                             "owned child outlived the bounded server shutdown"});
        }
        const auto next_wakeup =
            std::min(next_pane_program_deadline().value_or(shutdown_deadline), shutdown_deadline);
        const auto timeout_ms = std::max<std::int64_t>(
            0, std::chrono::ceil<std::chrono::milliseconds>(next_wakeup - now).count());
        std::vector<pollfd> readiness;
        for (auto descriptor : pane_program_readiness_descriptors()) {
            readiness.push_back({descriptor, POLLIN, 0});
        }
        const auto file_offset = readiness.size();
        const auto file_routes = state_->source_file_reader.readiness_routes();
        for (const auto &route : file_routes)
            readiness.push_back({route.descriptor, route.events, 0});
        if (::poll(readiness.data(), readiness.size(), static_cast<int>(timeout_ms)) < 0 &&
            errno != EINTR) {
            return std::unexpected(
                TmuxError{TmuxErrorCode::io, "owned child readiness failed during shutdown"});
        }
        for (std::size_t index = 0; index < file_routes.size(); ++index) {
            const auto events = readiness[file_offset + index].revents;
            if (events != 0)
                state_->source_file_reader.advance_ready(file_routes[index].id, events);
        }
    }
}
} // namespace tmux_cxx
