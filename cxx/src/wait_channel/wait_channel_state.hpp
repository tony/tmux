#pragma once

#include <chrono>
#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace tmux_cxx {
/** @brief Distinguish pending registration from completed, expired, and invalidated outcomes. */
enum class WaitChannelCompletionState { pending, ready, timed_out, closed };
/** @brief Retain one completion independently of its channel and server. */
struct WaitChannelCompletion {
    std::string channel; ///< Owned channel name used for exact registration removal.
    bool lock;           ///< Select FIFO lock waiters rather than signal waiters.
    std::optional<std::chrono::steady_clock::time_point> deadline; ///< Optional steady expiration.
    WaitChannelCompletionState state = WaitChannelCompletionState::pending; ///< Settled outcome.
};
/** @brief Retain upstream's separate global lock and remembered-signal flags. */
struct WaitChannel {
    bool locked = false; ///< Global lock remains acquired after waiter disposal.
    bool woken = false;  ///< Remembered signal persists while a locked channel cannot be removed.
    std::vector<std::shared_ptr<WaitChannelCompletion>>
        waiters; ///< Signal registrations in admission order.
    std::vector<std::shared_ptr<WaitChannelCompletion>>
        lockers; ///< Pending lock transfers in FIFO order.
};
/** @brief Retain bounded registrations while the server-owned store remains live. */
struct WaitChannelStoreState {
    std::map<std::string, WaitChannel, std::less<>>
        channels;            ///< Named server-global synchronization state.
    std::size_t waiting = 0; ///< Pending signal and lock registrations combined.
    bool open = true;        ///< Invalidation prevents later admission and completion observation.
    /** @brief Remove only this registration and reclaim an otherwise unused unlocked channel. */
    void cancel(const std::shared_ptr<WaitChannelCompletion> &completion) noexcept;
    /** @brief Expire pending registrations before a signal or lock transfer can settle them. */
    void expire(std::vector<std::shared_ptr<WaitChannelCompletion>> &registrations) noexcept;
};
} // namespace tmux_cxx
