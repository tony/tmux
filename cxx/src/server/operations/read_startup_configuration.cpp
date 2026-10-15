#include <tmux_cxx/server/operations/read_startup_configuration.hpp>

#include "configuration/server_startup_configuration.hpp"
#include "configuration/startup_configuration.hpp"
#include "protocol/native/framing.hpp"
#include <tmux_cxx/server/server.hpp>

namespace tmux_cxx {
StartupConfigurationSnapshot Server::startup_configuration() const {
    const auto &startup = ServerStartupConfiguration::borrow(*this);
    const auto phase = startup.started()
                           ? (startup.finished() ? StartupConfigurationPhase::complete
                                                 : StartupConfigurationPhase::running)
                           : (startup.finished() ? StartupConfigurationPhase::disabled
                                                 : StartupConfigurationPhase::configured);
    const auto causes = startup.causes();
    return {server_instance(), phase, {causes.begin(), causes.end()}, startup.causes_truncated()};
}

ReadStartupConfiguration::Request
ReadStartupConfiguration::read(protocol::native::NativePayloadReader &) {
    return {};
}

Result<ReadStartupConfiguration::Response> ReadStartupConfiguration::execute(Server &server,
                                                                             Request) {
    return server.startup_configuration();
}

protocol::native::OperationReply ReadStartupConfiguration::write(Response response) {
    protocol::native::NativePayloadWriter writer;
    writer.string(response.server_instance);
    writer.u16(static_cast<std::uint16_t>(response.phase));
    writer.u32(static_cast<std::uint32_t>(response.causes.size()));
    for (const auto &cause : response.causes)
        writer.string(cause);
    writer.u16(response.causes_truncated ? 1 : 0);
    return std::move(writer.bytes);
}
} // namespace tmux_cxx
