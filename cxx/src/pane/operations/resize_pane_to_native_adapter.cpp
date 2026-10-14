#include "connection/native_server_channel.hpp"
#include <tmux_cxx/pane/operations/resize_pane_to.hpp>

#include <stdexcept>
#include <utility>

namespace tmux_cxx {
Result<PaneSnapshot> ServerConnection::resize_pane_to(PaneId pane,
                                                      std::optional<std::uint32_t> columns,
                                                      std::optional<std::uint32_t> rows) {
    protocol::native::NativePayloadWriter arguments;
    arguments.u64(pane.value);
    arguments.u16(static_cast<std::uint16_t>((columns ? 1U : 0U) | (rows ? 2U : 0U)));
    if (columns) {
        arguments.u32(*columns);
    }
    if (rows) {
        arguments.u32(*rows);
    }
    auto reply = channel_->invoke_operation(ResizePaneTo::description, std::move(arguments));
    if (!reply) {
        return std::unexpected(reply.error());
    }
    try {
        protocol::native::NativePayloadReader reader(*reply);
        auto snapshot = reader.pane();
        reader.require_end();
        return snapshot;
    } catch (const std::exception &error) {
        return std::unexpected(channel_->operation_error(ResizePaneTo::description,
                                                         TmuxErrorCode::protocol, error.what()));
    }
}
} // namespace tmux_cxx
