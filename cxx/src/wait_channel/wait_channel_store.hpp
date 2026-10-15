#pragma once

#include <tmux_cxx/wait_channel/wait_channel_wait.hpp>

#include <chrono>
#include <memory>
#include <optional>
#include <string_view>

namespace tmux_cxx {
/** @brief Shared naming contract for signals and locks. */
inline constexpr std::string_view wait_channel_name_support =
    "channel names use 1..128 bytes without NUL";

/** @brief Own bounded named tmux signals, global locks, and FIFO pending registrations. */
class WaitChannelStore {
  public:
    /** @brief Establish the lifetime shared by all completion registrations. */
    WaitChannelStore();
    /** @brief Invalidate outstanding waits before releasing channel state. */
    ~WaitChannelStore();
    /** @brief Prevent duplicated store ownership. */
    WaitChannelStore(const WaitChannelStore &) = delete;
    /** @brief Prevent replacing a live registration store. */
    WaitChannelStore &operator=(const WaitChannelStore &) = delete;
    /** @brief Require a nonempty channel name of at most 128 bytes without NUL. */
    static Result<void> validate_name(std::string_view channel);
    /** @brief Consume a remembered signal or register one independently owned signal waiter. */
    Result<WaitChannelWait>
    wait_for_signal(std::string_view channel,
                    std::optional<std::chrono::steady_clock::time_point> deadline = std::nullopt);
    /** @brief Wake all current signal waiters or preserve upstream repeated pre-signal behavior. */
    Result<void> signal(std::string_view channel);
    /** @brief Acquire the global channel lock or join its FIFO lock waiters. */
    Result<WaitChannelWait>
    lock(std::string_view channel,
         std::optional<std::chrono::steady_clock::time_point> deadline = std::nullopt);
    /** @brief Transfer the global lock to its oldest waiter, or release it when none remain. */
    Result<void> unlock(std::string_view channel);
    /** @brief Close all outstanding registrations without dereferencing their owning waits. */
    void close() noexcept;

  private:
    /** @brief Prepare one registration before changing a channel's signal or lock state. */
    Result<WaitChannelWait>
    register_wait(std::string_view channel, bool lock,
                  std::optional<std::chrono::steady_clock::time_point> deadline);
    std::shared_ptr<WaitChannelStoreState>
        state_; ///< Exclusive store owner observed weakly by waits.
};
} // namespace tmux_cxx
