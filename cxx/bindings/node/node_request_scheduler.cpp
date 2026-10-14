#include "node_request_scheduler.hpp"

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

namespace tmux_cxx::node_binding {
/** @brief Retain worker queues and retirement until asynchronous joining completes. */
struct NodeRequestScheduler::State {
    /** @brief Configure immutable limits before any native work is admitted. */
    explicit State(NodeRequestLimits configured) : limits(configured) {}

    /** @brief Keep one bounded worker queue separate from the other operation lane. */
    struct Lane {
        /** @brief Retain a queued scope so cancellation can remove work before invocation. */
        struct QueuedRequest {
            std::shared_ptr<NativeRequestScope> scope; ///< One admitted native control scope.
            std::move_only_function<void()> execute;   ///< Preflight and native publication.
        };
        std::deque<QueuedRequest> queued; ///< Admitted native tasks.
        std::vector<std::thread> workers; ///< Threads joined by the control thread.
    };

    /** @brief Start workers lazily while admission retains the scheduling mutex. */
    void start(Lane &lane, std::size_t count) {
        if (!lane.workers.empty()) {
            return;
        }
        for (std::size_t index = 0; index < std::min(count, limits.max_pending); ++index) {
            lane.workers.emplace_back(
                /** @brief Process this lane without touching JavaScript handles. */
                [self = this, lane = &lane] { self->run(*lane); });
        }
    }

    /** @brief Execute queued requests and leave once closure drains this lane. */
    void run(Lane &lane) noexcept {
        for (;;) {
            std::move_only_function<void()> execute;
            {
                std::unique_lock lock(mutex);
                ready.wait(lock, /** @brief Wake for native work or admission closure. */
                           [&] { return closed || !lane.queued.empty(); });
                if (lane.queued.empty()) {
                    return;
                }
                execute = std::move(lane.queued.front().execute);
                lane.queued.pop_front();
            }
            execute();
        }
    }

    /** @brief Join native workers and await delivery retirement outside the JavaScript thread. */
    void join() noexcept {
        for (auto *lane : {&ordinary, &observations}) {
            for (auto &worker : lane->workers) {
                if (worker.joinable()) {
                    worker.join();
                }
            }
        }
        std::unique_lock lock(mutex);
        ready.wait(lock, /** @brief Finish drainage after every native result has retired. */
                   [&] { return pending.empty(); });
    }

    NodeRequestLimits limits;      ///< Immutable request bounds.
    std::mutex mutex;              ///< Protects admission, native queues, and drainage barriers.
    std::condition_variable ready; ///< Push-driven work and shutdown notification.
    Lane ordinary;                 ///< Capacity reserved for ordinary requests.
    Lane observations;             ///< Capacity reserved for waiting observations.
    std::vector<std::shared_ptr<NativeRequestScope>> pending; ///< Retained through delivery.
    bool closed = false; ///< Admission has ended and queued scopes have been cancelled.
};

NodeRequestScheduler::NodeRequestScheduler(NodeRequestLimits limits)
    : state_(std::make_shared<State>(limits)) {
    if (limits.timeout_ms < 1 || limits.timeout_ms > 900 || limits.max_pending == 0 ||
        limits.request_workers == 0 || limits.wait_workers == 0) {
        throw std::invalid_argument("invalid Node request limits");
    }
}

NodeRequestScheduler::~NodeRequestScheduler() { drain(); }

Result<void> NodeRequestScheduler::submit(std::shared_ptr<NativeRequestScope> scope, bool may_wait,
                                          std::move_only_function<void()> execute) {
    std::lock_guard lock(state_->mutex);
    if (state_->closed) {
        return std::unexpected(TmuxError{TmuxErrorCode::closed, "Node connection is closed"});
    }
    if (state_->pending.size() >= state_->limits.max_pending) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::backpressure, "Node request capacity is full"});
    }
    auto &lane = may_wait ? state_->observations : state_->ordinary;
    state_->start(lane, may_wait ? state_->limits.wait_workers : state_->limits.request_workers);
    state_->pending.push_back(scope);
    try {
        lane.queued.push_back({std::move(scope), std::move(execute)});
    } catch (...) {
        state_->pending.pop_back();
        throw;
    }
    state_->ready.notify_all();
    return {};
}

void NodeRequestScheduler::cancel(const std::shared_ptr<NativeRequestScope> &scope) noexcept {
    scope->cancel();
    std::move_only_function<void()> cancelled;
    {
        std::lock_guard lock(state_->mutex);
        for (auto *lane : {&state_->ordinary, &state_->observations}) {
            auto queued = std::ranges::find_if(
                lane->queued, /** @brief Locate work owned by this cancellation scope alone. */
                [&](const auto &request) { return request.scope == scope; });
            if (queued != lane->queued.end()) {
                cancelled = std::move(queued->execute);
                lane->queued.erase(queued);
                break;
            }
        }
    }
    if (cancelled) {
        // Cancelled preflight publishes completion without invoking a native operation.
        cancelled();
    }
}

void NodeRequestScheduler::retire(const std::shared_ptr<NativeRequestScope> &scope) noexcept {
    std::lock_guard lock(state_->mutex);
    std::erase(state_->pending, scope);
    state_->ready.notify_all();
}

void NodeRequestScheduler::close() noexcept {
    std::deque<State::Lane::QueuedRequest> ordinary;
    std::deque<State::Lane::QueuedRequest> observations;
    {
        std::lock_guard lock(state_->mutex);
        state_->closed = true;
        for (auto &scope : state_->pending) {
            scope->cancel();
        }
        ordinary.swap(state_->ordinary.queued);
        observations.swap(state_->observations.queued);
        state_->ready.notify_all();
    }
    for (auto *lane : {&ordinary, &observations}) {
        for (auto &request : *lane) {
            request.execute();
        }
    }
}

void NodeRequestScheduler::drain() noexcept {
    close();
    state_->join();
}

const NodeRequestLimits &NodeRequestScheduler::limits() const noexcept { return state_->limits; }
} // namespace tmux_cxx::node_binding
