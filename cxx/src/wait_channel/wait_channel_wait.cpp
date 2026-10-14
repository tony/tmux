#include <tmux_cxx/wait_channel/wait_channel_wait.hpp>

#include "wait_channel/wait_channel_state.hpp"

#include <utility>

namespace tmux_cxx {
WaitChannelWait::WaitChannelWait(std::shared_ptr<WaitChannelCompletion> completion,
                                 std::weak_ptr<WaitChannelStoreState> owner) noexcept
    : completion_(std::move(completion)), owner_(std::move(owner)) {}
WaitChannelWait::~WaitChannelWait() { release(); }
WaitChannelWait::WaitChannelWait(WaitChannelWait &&other) noexcept = default;
WaitChannelWait &WaitChannelWait::operator=(WaitChannelWait &&other) noexcept {
    if (this != &other) {
        release();
        completion_ = std::move(other.completion_);
        owner_ = std::move(other.owner_);
    }
    return *this;
}
void WaitChannelWait::release() noexcept {
    if (completion_ && completion_->state == WaitChannelCompletionState::pending) {
        if (const auto owner = owner_.lock())
            owner->cancel(completion_);
    }
}
Result<bool> WaitChannelWait::poll() {
    const auto owner = owner_.lock();
    if (!completion_ || !owner || !owner->open)
        return std::unexpected(TmuxError{TmuxErrorCode::closed, "wait channel store is closed"});
    if (completion_->state == WaitChannelCompletionState::pending && completion_->deadline &&
        std::chrono::steady_clock::now() >= *completion_->deadline) {
        owner->cancel(completion_);
        completion_->state = WaitChannelCompletionState::timed_out;
    }
    if (completion_->state == WaitChannelCompletionState::timed_out)
        return std::unexpected(TmuxError{TmuxErrorCode::timeout, "wait channel deadline expired"});
    if (completion_->state == WaitChannelCompletionState::closed)
        return std::unexpected(TmuxError{TmuxErrorCode::closed, "wait channel store is closed"});
    return completion_->state == WaitChannelCompletionState::ready;
}
std::optional<std::chrono::steady_clock::time_point>
WaitChannelWait::next_deadline() const noexcept {
    const auto owner = owner_.lock();
    if (!completion_ || !owner || !owner->open ||
        completion_->state != WaitChannelCompletionState::pending)
        return std::nullopt;
    return completion_->deadline;
}
} // namespace tmux_cxx
