#include <tmux_cxx/hook/operations/read_hook_diagnostics.hpp>

#include "hook/hook_diagnostic_codec.hpp"
#include "hook/server_hook_events.hpp"
#include <tmux_cxx/server/server.hpp>

namespace tmux_cxx {
HookDiagnosticsSnapshot Server::hook_diagnostics() const {
    const auto &diagnostics = ServerHookEvents::diagnostics(*this);
    HookDiagnosticsSnapshot snapshot{server_instance(), {}, diagnostics.discarded()};
    snapshot.records.reserve(diagnostics.records().size());
    for (const auto &record : diagnostics.records()) {
        const auto &invocation = record.invocation;
        auto subject = std::visit(
            /** @brief Copy command arguments or entity facts without retaining execution state. */
            [](const auto &value) -> HookSubjectSnapshot {
                if constexpr (std::same_as<std::decay_t<decltype(value)>, CommandHookSubject>) {
                    const auto arguments = value.arguments->positional();
                    CommandHookSnapshot command{
                        value.name, {}, {arguments.begin(), arguments.end()}};
                    for (const auto &flag : value.arguments->flags())
                        command.flags.push_back(
                            {flag.name, static_cast<std::uint32_t>(flag.count), flag.values});
                    return command;
                } else {
                    return value;
                }
            },
            invocation.subject);
        std::optional<HookTargetSnapshot> target;
        if (invocation.target) {
            const auto &captured = *invocation.target;
            target = {captured.session, captured.window_link, captured.window, captured.pane};
        }
        snapshot.records.push_back({std::string(invocation.description.name),
                                    invocation.description.scope, std::move(subject), target,
                                    record.error});
    }
    return snapshot;
}

ReadHookDiagnostics::Request ReadHookDiagnostics::read(protocol::native::NativePayloadReader &) {
    return {};
}
Result<ReadHookDiagnostics::Response> ReadHookDiagnostics::execute(Server &server, Request) {
    return server.hook_diagnostics();
}
protocol::native::OperationReply ReadHookDiagnostics::write(Response response) {
    protocol::native::NativePayloadWriter writer;
    protocol::native::write_hook_diagnostics_snapshot(writer, response);
    return std::move(writer.bytes);
}
} // namespace tmux_cxx
