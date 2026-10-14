/*
 * Signal and lock transitions derived from tmux cmd-wait-for.c at
 * 81f88f8517c9fc5371b56cf117530c6b477c96ac (3.7), identical in 3.4.
 *
 * Copyright (c) 2013 Nicholas Marriott <nicholas.marriott@gmail.com>
 * Copyright (c) 2013 Thiago de Arruda <tpadilha84@gmail.com>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF MIND, USE, DATA OR PROFITS, WHETHER
 * IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING
 * OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */
#include "wait_channel/wait_channel_store.hpp"

#include "wait_channel/wait_channel_state.hpp"

#include <algorithm>
#include <string>
#include <utility>

namespace tmux_cxx {
namespace {
constexpr std::size_t maximum_channels = 256; ///< Bound retained named synchronization state.
constexpr std::size_t maximum_waiters =
    256; ///< Bound combined pending signal and lock registrations.

/** @brief Report closed admission or reject channel spelling before accessing its state. */
Result<void> validate_admission(const WaitChannelStoreState &state, std::string_view channel) {
    if (!state.open)
        return std::unexpected(TmuxError{TmuxErrorCode::closed, "wait channel store is closed"});
    return WaitChannelStore::validate_name(channel);
}
} // namespace

void WaitChannelStoreState::cancel(
    const std::shared_ptr<WaitChannelCompletion> &completion) noexcept {
    const auto channel = channels.find(completion->channel);
    if (channel == channels.end())
        return;
    auto &registrations = completion->lock ? channel->second.lockers : channel->second.waiters;
    const auto registration = std::ranges::find(registrations, completion);
    if (registration == registrations.end())
        return;
    registrations.erase(registration);
    --waiting;
    if (!channel->second.locked && !channel->second.woken && channel->second.waiters.empty() &&
        channel->second.lockers.empty())
        channels.erase(channel);
}
void WaitChannelStoreState::expire(
    std::vector<std::shared_ptr<WaitChannelCompletion>> &registrations) noexcept {
    const auto now = std::chrono::steady_clock::now();
    std::erase_if(
        registrations,
        /** @brief Retire elapsed registrations before considering signal or lock completion. */
        [this, now](const auto &completion) {
            if (!completion->deadline || now < *completion->deadline)
                return false;
            completion->state = WaitChannelCompletionState::timed_out;
            --waiting;
            return true;
        });
}
WaitChannelStore::WaitChannelStore() : state_(std::make_shared<WaitChannelStoreState>()) {}
WaitChannelStore::~WaitChannelStore() { close(); }
Result<void> WaitChannelStore::validate_name(std::string_view channel) {
    if (channel.empty() || channel.size() > 128 || channel.find('\0') != std::string_view::npos)
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "wait channel names require 1..128 bytes without NUL"});
    return {};
}
Result<WaitChannelWait>
WaitChannelStore::register_wait(std::string_view name, bool lock,
                                std::optional<std::chrono::steady_clock::time_point> deadline) {
    if (auto valid = validate_admission(*state_, name); !valid)
        return std::unexpected(valid.error());
    if (deadline && std::chrono::steady_clock::now() >= *deadline) {
        // Expired admission cannot consume a remembered signal or acquire a global lock.
        auto expired = std::make_shared<WaitChannelCompletion>(
            WaitChannelCompletion{std::string(name), lock, deadline});
        return WaitChannelWait{std::move(expired), state_};
    }
    auto channel = state_->channels.find(name);
    const bool immediate = channel != state_->channels.end() &&
                           (lock ? !channel->second.locked : channel->second.woken);
    if (channel == state_->channels.end() && state_->channels.size() >= maximum_channels)
        return std::unexpected(
            TmuxError{TmuxErrorCode::backpressure, "wait channel limit reached"});
    if (!immediate && !(lock && channel == state_->channels.end()) &&
        state_->waiting >= maximum_waiters)
        return std::unexpected(
            TmuxError{TmuxErrorCode::backpressure, "wait registration limit reached"});
    auto completion = std::make_shared<WaitChannelCompletion>(
        WaitChannelCompletion{std::string(name), lock, deadline});
    if (channel == state_->channels.end()) {
        WaitChannel prepared;
        if (lock) {
            prepared.locked = true;
            completion->state = WaitChannelCompletionState::ready;
        } else {
            prepared.waiters.push_back(completion);
        }
        state_->channels.emplace(std::string(name), std::move(prepared));
        if (!lock)
            ++state_->waiting;
        return WaitChannelWait{std::move(completion), state_};
    }
    if (immediate) {
        if (lock)
            channel->second.locked = true;
        else if (!channel->second.locked && channel->second.waiters.empty())
            state_->channels.erase(channel);
        completion->state = WaitChannelCompletionState::ready;
    } else {
        auto &registrations = lock ? channel->second.lockers : channel->second.waiters;
        registrations.push_back(completion);
        ++state_->waiting;
    }
    return WaitChannelWait{std::move(completion), state_};
}
Result<WaitChannelWait>
WaitChannelStore::wait_for_signal(std::string_view channel,
                                  std::optional<std::chrono::steady_clock::time_point> deadline) {
    return register_wait(channel, false, deadline);
}
Result<WaitChannelWait>
WaitChannelStore::lock(std::string_view channel,
                       std::optional<std::chrono::steady_clock::time_point> deadline) {
    return register_wait(channel, true, deadline);
}
Result<void> WaitChannelStore::signal(std::string_view name) {
    if (auto valid = validate_admission(*state_, name); !valid)
        return valid;
    auto channel = state_->channels.find(name);
    if (channel == state_->channels.end()) {
        if (state_->channels.size() >= maximum_channels)
            return std::unexpected(
                TmuxError{TmuxErrorCode::backpressure, "wait channel limit reached"});
        channel = state_->channels.emplace(std::string(name), WaitChannel{}).first;
    }
    auto &value = channel->second;
    state_->expire(value.waiters);
    if (value.waiters.empty() && !value.woken) {
        value.woken = true;
        return {};
    }
    for (const auto &completion : value.waiters)
        completion->state = WaitChannelCompletionState::ready;
    state_->waiting -= value.waiters.size();
    value.waiters.clear();
    // Woken removal follows tmux; empty unwoken state is equivalent to absence.
    if (!value.locked)
        state_->channels.erase(channel);
    return {};
}
Result<void> WaitChannelStore::unlock(std::string_view name) {
    if (auto valid = validate_admission(*state_, name); !valid)
        return valid;
    const auto channel = state_->channels.find(name);
    if (channel == state_->channels.end() || !channel->second.locked)
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "channel " + std::string(name) + " not locked"});
    auto &value = channel->second;
    state_->expire(value.lockers);
    if (!value.lockers.empty()) {
        value.lockers.front()->state = WaitChannelCompletionState::ready;
        value.lockers.erase(value.lockers.begin());
        --state_->waiting;
    } else {
        value.locked = false;
        if (value.waiters.empty())
            state_->channels.erase(channel);
    }
    return {};
}
void WaitChannelStore::close() noexcept {
    state_->open = false;
    for (auto &[name, channel] : state_->channels) {
        (void)name;
        for (const auto &completion : channel.waiters)
            completion->state = WaitChannelCompletionState::closed;
        for (const auto &completion : channel.lockers)
            completion->state = WaitChannelCompletionState::closed;
    }
    state_->channels.clear();
    state_->waiting = 0;
}
} // namespace tmux_cxx
