#include <tmux_cxx/server/server.hpp>

#include "server/state.hpp"

namespace tmux_cxx {
namespace {
/** @brief Translate a bounded native duration or preserve an indefinite stock wait. */
Result<std::optional<std::chrono::steady_clock::time_point>>
wait_deadline(std::optional<std::uint32_t> timeout_ms) {
    if (!timeout_ms)
        return std::optional<std::chrono::steady_clock::time_point>{};
    if (*timeout_ms == 0 || *timeout_ms > 750)
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "wait channel duration requires 1..750 milliseconds"});
    return std::optional{std::chrono::steady_clock::now() + std::chrono::milliseconds(*timeout_ms)};
}
} // namespace
Result<WaitChannelWait> Server::wait_for_signal(std::string_view channel,
                                                std::optional<std::uint32_t> timeout_ms) {
    auto deadline = wait_deadline(timeout_ms);
    if (!deadline)
        return std::unexpected(deadline.error());
    return state_->wait_channel_store.wait_for_signal(channel, *deadline);
}
Result<void> Server::signal_wait_channel(std::string_view channel) {
    return state_->wait_channel_store.signal(channel);
}
Result<WaitChannelWait> Server::lock_wait_channel(std::string_view channel,
                                                  std::optional<std::uint32_t> timeout_ms) {
    auto deadline = wait_deadline(timeout_ms);
    if (!deadline)
        return std::unexpected(deadline.error());
    return state_->wait_channel_store.lock(channel, *deadline);
}
Result<void> Server::unlock_wait_channel(std::string_view channel) {
    return state_->wait_channel_store.unlock(channel);
}
} // namespace tmux_cxx
