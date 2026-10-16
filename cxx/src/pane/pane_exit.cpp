#include "pane/pane_exit.hpp"

#include "hook/server_hook_events.hpp"
#include "pane/pane.hpp"
#include "server/state.hpp"
#include "window/window_hooks.hpp"

#include <algorithm>

namespace tmux_cxx {
Result<std::vector<PaneOutputCursor>> PaneExit::collect_ready(Server &server) {
    std::vector<PaneOutputCursor> ready;
    for (const auto &[identity, program] : server.state_->pane_programs) {
        const auto entry = server.state_->panes.find(identity);
        if (!program.reaped() || entry == server.state_->panes.end())
            continue;
        auto &pane = *entry->second;
        if (!pane.exit_drained) {
            pane.program_input.close_admission();
            pane.terminal_replies.clear();
            const auto drained = pane.advance_pty_io();
            if (!drained)
                return std::unexpected(drained.error());
            if (*drained == Pane::PtyReadProgress::exhausted ||
                *drained == Pane::PtyReadProgress::blocked)
                continue;
            pane.pty.reset();
            pane.exit_drained = true;
        }
        ready.push_back({server.state_->server_instance, identity, pane.output.tail_offset()});
    }
    return ready;
}

bool PaneExit::has_runnable_work(const Server &server) {
    return std::ranges::any_of(
        server.state_->pane_programs,
        /** @brief Keep final drain and publication runnable after child
           readiness has been collected. */
        [&](const auto &entry) { return collecting_output(server, entry.first); });
}

bool PaneExit::collecting_output(const Server &server, PaneId pane) {
    const auto program = server.state_->pane_programs.find(pane);
    return program != server.state_->pane_programs.end() && program->second.reaped() &&
           server.state_->panes.contains(pane);
}

bool PaneExit::output_drained(const Server &server, PaneId pane) {
    const auto entry = server.state_->panes.find(pane);
    return entry != server.state_->panes.end() && entry->second->exit_drained;
}

Result<void> PaneExit::commit_ready(Server &server, const PaneOutputCursor &tail) {
    auto &state = *server.state_;
    if (tail.server_instance != state.server_instance)
        return std::unexpected(
            TmuxError{TmuxErrorCode::wrong_server, "pane exit tail belongs to another server"});
    const auto entry = state.panes.find(tail.pane);
    if (entry == state.panes.end())
        return std::unexpected(
            TmuxError{TmuxErrorCode::not_found, "completed pane no longer exists"});
    const auto program = state.pane_programs.find(tail.pane);
    if (!entry->second->exit_drained || program == state.pane_programs.end() ||
        !program->second.reaped() || entry->second->output.tail_offset() != tail.offset)
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "pane exit requires its drained final output tail"});
    auto &window = state.windows.at(entry->second->window);
    if (window.pane_order.size() == 1) {
        const auto memberships = window.links;
        ServerHookEvents::record(server, window_hooks::layout_changed, window.id);
        for (const auto membership : memberships) {
            if (auto removed = server.unlink_window(membership); !removed)
                return removed;
        }
        return {};
    }
    auto candidate = window.unzoomed_layout();
    if (auto removed = candidate.remove(tail.pane); !removed)
        return removed;
    auto order = window.pane_order;
    const auto position = std::ranges::find(order, tail.pane);
    if (position == order.end())
        return std::unexpected(
            TmuxError{TmuxErrorCode::protocol, "completed pane is absent from window order"});
    const auto replacement =
        position == order.begin() ? *std::next(position) : *std::prev(position);
    order.erase(position);
    std::optional<WindowZoom> zoom;
    if (window.zoom && window.zoom->pane != tail.pane) {
        zoom.emplace(WindowZoom{window.zoom->pane, std::move(candidate)});
        candidate = WindowLayout{zoom->pane, window.size};
    }
    const auto previous = window.pane_geometries();
    const auto geometries = window_pane_geometries(candidate, zoom);
    auto resized = state.resize_pane_terminals(geometries, previous);
    if (!resized)
        return std::unexpected(resized.error());
    const bool unzoomed = window.zoom && window.zoom->pane == tail.pane;
    const bool selection_changed = window.active == tail.pane;
    window.layout = std::move(candidate);
    window.zoom = std::move(zoom);
    window.pane_order = std::move(order);
    if (unzoomed)
        ServerHookEvents::record(server, window_hooks::layout_changed, window.id);
    ServerHookEvents::record(server, window_hooks::layout_changed, window.id);
    if (selection_changed) {
        window.active = replacement;
        ServerHookEvents::record(server, window_hooks::pane_changed, window.id);
    }
    window.revision = ++state.revision;
    state.commit_pane_copy_resizes(*resized);
    server.retire_pane(tail.pane);
    return {};
}
} // namespace tmux_cxx
