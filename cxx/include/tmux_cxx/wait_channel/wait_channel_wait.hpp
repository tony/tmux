#pragma once

#include <tmux_cxx/tmux_error.hpp>

#include <chrono>
#include <memory>
#include <optional>

namespace tmux_cxx {
class WaitChannelStore;
struct WaitChannelStoreState;
struct WaitChannelCompletion;

/** @brief Own one wait registration without retaining the server or unlocking acquired global
 * locks.
 * Poll and disposal require the same serialized access as Server mutations.
 * @ingroup waitchannels */
class WaitChannelWait {
  public:
    /** @brief Cancel only this pending registration when its owner is released. */
    ~WaitChannelWait();
    /** @brief Transfer one registration without cancelling its wait. */
    WaitChannelWait(WaitChannelWait &&other) noexcept;
    /** @brief Cancel the prior registration before taking another wait. */
    WaitChannelWait &operator=(WaitChannelWait &&other) noexcept;
    /** @brief Prevent duplicated registration ownership. */
    WaitChannelWait(const WaitChannelWait &) = delete;
    /** @brief Prevent replacing registration ownership through copying. */
    WaitChannelWait &operator=(const WaitChannelWait &) = delete;
    /** @brief Report completion, expire this registration, or report closure without blocking. */
    Result<bool> poll();
    /** @brief Return the pending wait's steady deadline, or no deadline after completion. */
    std::optional<std::chrono::steady_clock::time_point> next_deadline() const noexcept;

  private:
    friend class WaitChannelStore;
    /** @brief Retain this registration and weakly observe its store lifetime. */
    WaitChannelWait(std::shared_ptr<WaitChannelCompletion> completion,
                    std::weak_ptr<WaitChannelStoreState> owner) noexcept;
    /** @brief Unregister only this pending wait while its store still exists. */
    void release() noexcept;
    std::shared_ptr<WaitChannelCompletion>
        completion_; ///< Owned completion independent of server lifetime.
    std::weak_ptr<WaitChannelStoreState> owner_; ///< Non-owning registration store lifetime.
};
} // namespace tmux_cxx
