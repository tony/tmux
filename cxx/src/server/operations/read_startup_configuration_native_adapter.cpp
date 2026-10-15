#include "connection/native_server_channel.hpp"
#include "text/utf8.hpp"
#include <tmux_cxx/server/operations/read_startup_configuration.hpp>

#include <algorithm>
#include <stdexcept>

namespace tmux_cxx {
Result<StartupConfigurationSnapshot> ServerConnection::startup_configuration() {
    auto reply = invoke_operation(ReadStartupConfiguration::description, {});
    if (!reply)
        return std::unexpected(reply.error());
    try {
        protocol::native::NativePayloadReader reader(*reply);
        auto owner = reader.string();
        const auto phase = reader.u16();
        const auto count = reader.u32();
        if (phase > static_cast<std::uint16_t>(StartupConfigurationPhase::complete) ||
            count > reader.remaining().size() / sizeof(std::uint32_t))
            throw std::invalid_argument("invalid startup configuration phase or cause count");
        std::vector<std::string> causes;
        causes.reserve(count);
        for (std::uint32_t index = 0; index < count; ++index) {
            auto cause = reader.string();
            if (!text::valid_utf8(cause) ||
                std::ranges::any_of(
                    cause, /** @brief Reject control bytes in one-line diagnostics. */
                    [](unsigned char byte) { return byte < 0x20 || byte == 0x7f; }))
                throw std::invalid_argument("invalid startup configuration diagnostic text");
            causes.push_back(std::move(cause));
        }
        const auto truncated = reader.u16();
        reader.require_end();
        if (owner != channel_->observed_server_instance() || truncated > 1)
            throw std::invalid_argument("invalid startup configuration ownership or truncation");
        return StartupConfigurationSnapshot{std::move(owner),
                                            static_cast<StartupConfigurationPhase>(phase),
                                            std::move(causes), truncated != 0};
    } catch (const std::invalid_argument &error) {
        return std::unexpected(channel_->operation_error(ReadStartupConfiguration::description,
                                                         TmuxErrorCode::protocol, error.what()));
    } catch (const std::length_error &error) {
        return std::unexpected(channel_->operation_error(ReadStartupConfiguration::description,
                                                         TmuxErrorCode::protocol, error.what()));
    }
}
} // namespace tmux_cxx
