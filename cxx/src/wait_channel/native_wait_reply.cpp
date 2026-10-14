#include "wait_channel/native_wait_reply.hpp"

#include <optional>
#include <stdexcept>
#include <utility>

namespace tmux_cxx {
protocol::native::OperationReply write_wait_channel_reply(WaitChannelWait wait) {
    auto deadline = wait.next_deadline();
    if (!deadline) {
        const auto ready = wait.poll();
        if (ready && *ready)
            return protocol::native::Bytes{};
        if (ready)
            throw std::invalid_argument("native wait channel requires a bounded deadline");
        deadline = protocol::native::Clock::now();
    }
    /** @brief Observe owned completion without borrowing server entities or repeating admission. */
    auto resume = [wait = std::move(wait)](
                      Server &) mutable -> Result<std::optional<protocol::native::Bytes>> {
        auto ready = wait.poll();
        if (!ready)
            return std::unexpected(ready.error());
        if (*ready)
            return std::optional<protocol::native::Bytes>{std::in_place};
        return std::optional<protocol::native::Bytes>{};
    };
    return protocol::native::PendingReply{*deadline, std::move(resume)};
}
} // namespace tmux_cxx
