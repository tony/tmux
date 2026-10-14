#include "wait_channel/wait_channel_store.hpp"
#include "wait_channel/wait_for_command.hpp"

#include <tmux_cxx/server/server.hpp>
#include <tmux_cxx/wait_channel/operations/lock_wait_channel.hpp>
#include <tmux_cxx/wait_channel/operations/signal_wait_channel.hpp>
#include <tmux_cxx/wait_channel/operations/unlock_wait_channel.hpp>
#include <tmux_cxx/wait_channel/operations/wait_for_signal.hpp>

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <optional>
#include <string>
#include <vector>

namespace tmux_cxx {
namespace {
/** @brief Preserve the upstream distinction between one remembered signal and two pre-signals. */
TEST(WaitChannel, SignalWakesAllAndRepeatedPreSignalsRemoveLatch) {
    WaitChannelStore store;
    auto first = store.wait_for_signal("gate");
    auto second = store.wait_for_signal("gate");
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    ASSERT_TRUE(first->poll());
    EXPECT_FALSE(*first->poll());
    ASSERT_TRUE(store.signal("gate"));
    EXPECT_EQ(first->poll().value(), true);
    EXPECT_EQ(second->poll().value(), true);
    auto following = store.wait_for_signal("gate");
    ASSERT_TRUE(following);
    EXPECT_EQ(following->poll().value(), false);
    ASSERT_TRUE(store.signal("gate"));

    ASSERT_TRUE(store.signal("remembered"));
    auto remembered = store.wait_for_signal("remembered");
    ASSERT_TRUE(remembered);
    EXPECT_EQ(remembered->poll().value(), true);
    auto consumed = store.wait_for_signal("remembered");
    ASSERT_TRUE(consumed);
    EXPECT_EQ(consumed->poll().value(), false);

    ASSERT_TRUE(store.signal("twice"));
    ASSERT_TRUE(store.signal("twice"));
    auto twice = store.wait_for_signal("twice");
    ASSERT_TRUE(twice);
    EXPECT_EQ(twice->poll().value(), false);
}

/** @brief Transfer acquired global locks FIFO without releasing them through waiter disposal. */
TEST(WaitChannel, LockTransferAndLockedRememberedSignals) {
    WaitChannelStore store;
    {
        auto acquired = store.lock("lock");
        ASSERT_TRUE(acquired);
        EXPECT_EQ(acquired->poll().value(), true);
    }
    {
        auto cancelled = store.lock("lock");
        ASSERT_TRUE(cancelled);
        EXPECT_EQ(cancelled->poll().value(), false);
    }
    auto first = store.lock("lock");
    auto second = store.lock("lock");
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    ASSERT_TRUE(store.unlock("lock"));
    EXPECT_EQ(first->poll().value(), true);
    EXPECT_EQ(second->poll().value(), false);
    first = std::unexpected(TmuxError{TmuxErrorCode::cancelled, "drop acquired wait"});
    EXPECT_EQ(second->poll().value(), false);
    ASSERT_TRUE(store.unlock("lock"));
    EXPECT_EQ(second->poll().value(), true);

    ASSERT_TRUE(store.signal("lock"));
    ASSERT_TRUE(store.signal("lock"));
    auto retained_first = store.wait_for_signal("lock");
    auto retained_second = store.wait_for_signal("lock");
    ASSERT_TRUE(retained_first);
    ASSERT_TRUE(retained_second);
    EXPECT_EQ(retained_first->poll().value(), true);
    EXPECT_EQ(retained_second->poll().value(), true);
    ASSERT_TRUE(store.unlock("lock"));
    auto after_unlock = store.wait_for_signal("lock");
    ASSERT_TRUE(after_unlock);
    EXPECT_EQ(after_unlock->poll().value(), false);
    auto unlocked = store.unlock("lock");
    ASSERT_FALSE(unlocked);
    EXPECT_EQ(unlocked.error().code, TmuxErrorCode::invalid_argument);
}

/** @brief Remove only cancelled registrations, retain sibling progress, and report owner closure.
 */
TEST(WaitChannel, CancellationDeadlineAndOwnerInvalidation) {
    std::optional<WaitChannelWait> outstanding;
    {
        WaitChannelStore store;
        auto cancelled = store.wait_for_signal("shared");
        auto sibling = store.wait_for_signal("shared");
        ASSERT_TRUE(cancelled);
        ASSERT_TRUE(sibling);
        cancelled = std::unexpected(TmuxError{TmuxErrorCode::cancelled, "drop own wait"});
        ASSERT_TRUE(store.signal("shared"));
        EXPECT_EQ(sibling->poll().value(), true);
        auto expired = store.wait_for_signal("expired", std::chrono::steady_clock::now());
        ASSERT_TRUE(expired);
        ASSERT_TRUE(expired->next_deadline());
        auto timeout = expired->poll();
        ASSERT_FALSE(timeout);
        EXPECT_EQ(timeout.error().code, TmuxErrorCode::timeout);
        EXPECT_FALSE(expired->next_deadline());
        auto pending = store.wait_for_signal("owned");
        ASSERT_TRUE(pending);
        outstanding.emplace(std::move(*pending));
    }
    auto closed = outstanding->poll();
    ASSERT_FALSE(closed);
    EXPECT_EQ(closed.error().code, TmuxErrorCode::closed);
    Server server;
    auto shutdown_wait = server.wait_for_signal("shutdown", std::nullopt);
    ASSERT_TRUE(shutdown_wait);
    ASSERT_TRUE(server.shutdown());
    auto shutdown_closed = shutdown_wait->poll();
    ASSERT_FALSE(shutdown_closed);
    EXPECT_EQ(shutdown_closed.error().code, TmuxErrorCode::closed);
}

/** @brief Reject invalid names and bounds before admission, then reclaim only unused channels. */
TEST(WaitChannel, BoundedAdmissionAndValidation) {
    Server server;
    for (const auto &name : {std::string{}, std::string(129, 'x'), std::string{"a\0b", 3}}) {
        auto rejected = server.signal_wait_channel(name);
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, TmuxErrorCode::invalid_argument);
    }
    ASSERT_TRUE(server.signal_wait_channel("valid"));
    for (const auto timeout : {0u, 751u}) {
        auto rejected = server.wait_for_signal("valid", timeout);
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, TmuxErrorCode::invalid_argument);
    }
    auto preserved = server.wait_for_signal("valid");
    ASSERT_TRUE(preserved);
    EXPECT_EQ(preserved->poll().value(), true);

    WaitChannelStore store;
    std::vector<WaitChannelWait> registrations;
    for (std::size_t index = 0; index < 256; ++index) {
        auto wait = store.wait_for_signal("channel-" + std::to_string(index));
        ASSERT_TRUE(wait);
        registrations.push_back(std::move(*wait));
    }
    auto channel_limit = store.signal("extra");
    ASSERT_FALSE(channel_limit);
    EXPECT_EQ(channel_limit.error().code, TmuxErrorCode::backpressure);
    auto waiter_limit = store.wait_for_signal("channel-0");
    ASSERT_FALSE(waiter_limit);
    EXPECT_EQ(waiter_limit.error().code, TmuxErrorCode::backpressure);
    registrations.pop_back();
    auto recovered = store.wait_for_signal("extra");
    ASSERT_TRUE(recovered);
    for (std::size_t index = 0; index < 255; ++index)
        ASSERT_TRUE(store.signal("channel-" + std::to_string(index)));
    ASSERT_TRUE(store.signal("extra"));
    EXPECT_EQ(registrations.front().poll().value(), true);
    auto fresh = store.wait_for_signal("fresh");
    ASSERT_TRUE(fresh);
}

/** @brief Preserve upstream signal-first flag precedence and reject invalid command grammar early.
 */
TEST(WaitChannel, CommandFlagPrecedenceAndEarlyValidation) {
    const std::array<std::string, 2> combined{"-SLU", "gate"};
    auto signal = WaitForCommand::read(combined);
    ASSERT_TRUE(signal);
    EXPECT_EQ(signal->action, WaitForCommand::Action::signal);
    const std::array<std::string, 2> lock_flags{"-UL", "gate"};
    auto lock = WaitForCommand::read(lock_flags);
    ASSERT_TRUE(lock);
    EXPECT_EQ(lock->action, WaitForCommand::Action::lock);
    const std::array<std::string, 2> unknown{"-X", "gate"};
    EXPECT_FALSE(WaitForCommand::read(unknown));
    const std::array<std::string, 1> invalid_name{std::string(129, 'x')};
    EXPECT_FALSE(WaitForCommand::read(invalid_name));
}
} // namespace
} // namespace tmux_cxx
