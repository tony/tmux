#pragma once

#include <tmux_cxx/connection/native_request_scope.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <cstddef>
#include <functional>
#include <memory>

/** @brief Keep Node scheduling within the binding without moving tmux behavior from C++. */
namespace tmux_cxx::node_binding {

/** @brief Bound ordinary requests, observations, and results awaiting JavaScript delivery. */
struct NodeRequestLimits {
    std::uint32_t timeout_ms = 900;  ///< Admission-time request deadline in milliseconds.
    std::size_t max_pending = 16;    ///< Queued, running, and undelivered request limit.
    std::size_t request_workers = 2; ///< Workers reserved for ordinary requests.
    std::size_t wait_workers = 2;    ///< Workers reserved for waiting observations.
};

/** @brief Own bounded native workers independently of libuv's shared pool. */
class NodeRequestScheduler {
  public:
    /** @brief Configure lazy worker lanes without connecting to a server. */
    explicit NodeRequestScheduler(NodeRequestLimits limits);
    /** @brief Release scheduling state after its cleanup bridge has drained native workers. */
    ~NodeRequestScheduler();
    /** @brief Prevent copying ownership of native worker lanes. */
    NodeRequestScheduler(const NodeRequestScheduler &) = delete;
    /** @brief Prevent replacing ownership of native worker lanes. */
    NodeRequestScheduler &operator=(const NodeRequestScheduler &) = delete;

    /** @brief Admit native work until its delivery retires, rejecting closed or full capacity. */
    Result<void> submit(std::shared_ptr<NativeRequestScope> scope, bool may_wait,
                        std::move_only_function<void()> execute);
    /** @brief Cancel one scope and publish queued cancellation without waiting for a worker. */
    void cancel(const std::shared_ptr<NativeRequestScope> &scope) noexcept;
    /** @brief Release one admission slot after JavaScript delivery or environment loss. */
    void retire(const std::shared_ptr<NativeRequestScope> &scope) noexcept;
    /** @brief Stop admission and cancel all owned scopes without joining on the caller thread. */
    void close() noexcept;
    /** @brief Join workers and await delivery retirement only from the native cleanup worker. */
    void drain() noexcept;
    /** @brief Read immutable scheduling bounds without touching JavaScript or native traffic. */
    const NodeRequestLimits &limits() const noexcept;

  private:
    struct State;
    std::shared_ptr<State> state_; ///< Native lifetime retained through off-thread joining.
};
} // namespace tmux_cxx::node_binding
