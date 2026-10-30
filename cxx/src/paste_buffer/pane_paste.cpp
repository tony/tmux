#include "paste_buffer/pane_paste.hpp"

#include "pane/pane.hpp"
#include "server/state.hpp"

#include <algorithm>
#include <utility>

namespace tmux_cxx {
static_assert(paste_buffer_byte_limit <= PaneProgramInput::byte_limit,
              "every stored paste must fit an empty pane input queue");

PanePaste::PanePaste(std::string server_instance, PaneId pane, std::string bytes)
    : server_instance_(std::move(server_instance)), pane_(pane), bytes_(std::move(bytes)) {}

PanePaste::PanePaste(PanePaste &&other) noexcept
    : server_instance_(std::move(other.server_instance_)),
      pane_(std::exchange(other.pane_, PaneId{})), bytes_(std::move(other.bytes_)) {}

Result<PanePaste> PanePaste::prepare(Server &server, PaneId pane_id,
                                     std::optional<std::string_view> name) {
    const auto pane = server.state_->panes.find(pane_id);
    if (pane == server.state_->panes.end()) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "pane no longer exists"});
    }
    if (pane->second->pty.get() < 0) {
        return std::unexpected(TmuxError{TmuxErrorCode::closed, "pane PTY is closed"});
    }
    if (!name && !pane->second->program_input.accepting_input()) {
        return std::unexpected(TmuxError{TmuxErrorCode::closed, "pane program input is closed"});
    }
    if (name && !valid_paste_buffer_name(*name)) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "invalid paste-buffer name"});
    }
    const auto *buffer = name ? server.state_->paste_buffer_store.find(*name)
                              : server.state_->paste_buffer_store.top();
    if (buffer == nullptr && name) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::not_found, "paste buffer no longer exists"});
    }
    auto bytes = buffer != nullptr ? buffer->bytes : std::string{};
    std::ranges::replace(bytes, '\n', '\r');
    return PanePaste{server.server_instance(), pane_id, std::move(bytes)};
}

Result<void> PanePaste::admit(Server &server) {
    if (pane_ == PaneId{}) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "pane paste was already consumed"});
    }
    if (server.server_instance() != server_instance_) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::wrong_server, "paste belongs to another server"});
    }
    const auto pane = server.state_->panes.find(pane_);
    if (pane == server.state_->panes.end()) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "pane no longer exists"});
    }
    if (pane->second->pty.get() < 0 || !pane->second->program_input.accepting_input()) {
        return std::unexpected(TmuxError{TmuxErrorCode::closed, "pane program input is closed"});
    }
    if (!bytes_.empty()) {
        const auto admitted = pane->second->admit_program_input(bytes_);
        if (!admitted)
            return admitted;
    }
    pane_ = {};
    bytes_.clear();
    return {};
}
} // namespace tmux_cxx
