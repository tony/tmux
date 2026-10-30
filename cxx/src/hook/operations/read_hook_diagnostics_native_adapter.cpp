#include "connection/native_server_channel.hpp"
#include "hook/hook_diagnostic_codec.hpp"
#include <tmux_cxx/hook/operations/read_hook_diagnostics.hpp>

#include <stdexcept>

namespace tmux_cxx {
Result<HookDiagnosticsSnapshot> ServerConnection::hook_diagnostics() try {
    auto reply = invoke_operation(ReadHookDiagnostics::description, {});
    if (!reply)
        return std::unexpected(reply.error());
    protocol::native::NativePayloadReader reader(*reply);
    auto snapshot = protocol::native::read_hook_diagnostics_snapshot(reader);
    reader.require_end();
    if (snapshot.server_instance != channel_->observed_server_instance())
        throw std::invalid_argument("hook diagnostics returned a different server");
    return snapshot;
} catch (const std::invalid_argument &error) {
    return std::unexpected(channel_->operation_error(ReadHookDiagnostics::description,
                                                     TmuxErrorCode::protocol, error.what()));
}
} // namespace tmux_cxx
