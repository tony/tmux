#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <stop_token>

namespace tmux_cxx {
class NativeRequestTransport;
class NativeServerChannel;

/** @brief Describe conservative server effects observed during one native request.
 * @ingroup connections */
enum class NativeRequestEffects : std::uint32_t {
    none = 0,             ///< No complete side-effecting request frame was sent.
    possible = 1,         ///< Complete request frame was sent; effects may have occurred.
    reported_success = 2, ///< The identity-accepted peer reported successful operation completion.
};

/** @brief Own one request's cancellation, absolute deadline, and conservative effect observations.
 * @ingroup connections */
class NativeRequestScope {
  public:
    /** @brief Establish an admission-time deadline from a timeout of 1 through 900 milliseconds. */
    explicit NativeRequestScope(std::uint32_t timeout_ms = 900);
    /** @brief Request cancellation without undoing effects already observed. */
    void cancel() noexcept;
    /** @brief Borrow this request's independently owned cancellation token. */
    std::stop_token stop_token() const noexcept;
    /** @brief Return the absolute deadline established when this request was admitted. */
    std::chrono::steady_clock::time_point deadline() const noexcept;
    /** @brief Read effects after completion; peer success does not prove delivery to the program.
     */
    NativeRequestEffects effects() const noexcept;

  private:
    /** @brief Record a complete side-effecting frame accepted by the socket. */
    void mark_possible() noexcept;
    /** @brief Record an identity-accepted successful reply without claiming downstream delivery. */
    void mark_reported_success() noexcept;
    friend class NativeRequestTransport;
    friend class NativeServerChannel;
    std::stop_source
        cancellation_; ///< Stop ownership independent of connections and sibling requests.
    std::chrono::steady_clock::time_point deadline_; ///< Immutable admission-time deadline.
    std::atomic<NativeRequestEffects> effects_{
        NativeRequestEffects::none}; ///< Conservative effect observation.
};
} // namespace tmux_cxx
