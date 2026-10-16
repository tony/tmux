#include <tmux_cxx/pane/operations/read_pane_status.hpp>

#include "pane/pane.hpp"
#include "protocol/native/framing.hpp"
#include "server/state.hpp"

namespace tmux_cxx {
Result<PaneStatusSnapshot> Server::pane_status(PaneId pane_id) const {
    const auto entry = state_->panes.find(pane_id);
    if (entry == state_->panes.end()) {
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "pane no longer exists"});
    }
    const auto &pane = *entry->second;
    const auto usage = pane.terminal.history_usage();
    const auto program = state_->pane_programs.find(pane_id);
    const bool dead = pane.pty.get() < 0 && program != state_->pane_programs.end() &&
                      program->second.wait_status().has_value();
    return PaneStatusSnapshot{state_->server_instance,
                              pane_id,
                              usage.lines,
                              usage.limit,
                              usage.allocated_bytes,
                              dead,
                              pane.terminal.revision() + static_cast<std::uint64_t>(dead)};
}

ReadPaneStatus::Request ReadPaneStatus::read(protocol::native::NativePayloadReader &reader) {
    return {PaneId{reader.u64()}};
}

Result<ReadPaneStatus::Response> ReadPaneStatus::execute(Server &server, Request request) {
    return server.pane_status(request.pane);
}

protocol::native::OperationReply ReadPaneStatus::write(Response response) {
    protocol::native::NativePayloadWriter reply;
    reply.string(response.server_instance);
    reply.u64(response.pane.value);
    reply.u32(response.history_size);
    reply.u32(response.history_limit);
    reply.u64(response.history_bytes);
    reply.u16(response.dead ? 1 : 0);
    reply.u64(response.revision);
    return std::move(reply.bytes);
}
} // namespace tmux_cxx
