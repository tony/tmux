#include "connection/native_server_channel.hpp"
#include <tmux_cxx/pane/operations/read_pane_status.hpp>

#include <stdexcept>

namespace tmux_cxx {
Result<PaneStatusSnapshot> ServerConnection::pane_status(PaneId pane) {
    protocol::native::NativePayloadWriter arguments;
    arguments.u64(pane.value);
    auto reply = invoke_operation(ReadPaneStatus::description, std::move(arguments));
    if (!reply)
        return std::unexpected(reply.error());
    try {
        protocol::native::NativePayloadReader reader(*reply);
        PaneStatusSnapshot snapshot{};
        snapshot.server_instance = reader.string();
        snapshot.pane = PaneId{reader.u64()};
        snapshot.history_size = reader.u32();
        snapshot.history_limit = reader.u32();
        snapshot.history_bytes = reader.u64();
        const auto dead = reader.u16();
        snapshot.dead = dead != 0;
        snapshot.revision = reader.u64();
        reader.require_end();
        if (snapshot.server_instance != channel_->observed_server_instance() ||
            snapshot.pane != pane || pane.value == 0 || dead > 1 ||
            snapshot.history_size > snapshot.history_limit || snapshot.history_limit > 1000) {
            throw std::invalid_argument(
                "invalid pane status owner, identity, history, or exit flag");
        }
        return snapshot;
    } catch (const std::invalid_argument &error) {
        return std::unexpected(channel_->operation_error(ReadPaneStatus::description,
                                                         TmuxErrorCode::protocol, error.what()));
    }
}
} // namespace tmux_cxx
