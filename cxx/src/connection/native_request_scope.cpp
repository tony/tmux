#include <tmux_cxx/connection/native_request_scope.hpp>

#include <stdexcept>

namespace tmux_cxx {
NativeRequestScope::NativeRequestScope(std::uint32_t timeout_ms) {
    if (timeout_ms == 0 || timeout_ms > 900) {
        throw std::invalid_argument("native request timeout requires 1 through 900 milliseconds");
    }
    deadline_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
}

void NativeRequestScope::cancel() noexcept { (void)cancellation_.request_stop(); }

std::stop_token NativeRequestScope::stop_token() const noexcept {
    return cancellation_.get_token();
}

std::chrono::steady_clock::time_point NativeRequestScope::deadline() const noexcept {
    return deadline_;
}

NativeRequestEffects NativeRequestScope::effects() const noexcept { return effects_.load(); }

void NativeRequestScope::mark_possible() noexcept {
    effects_.store(NativeRequestEffects::possible);
}

void NativeRequestScope::mark_reported_success() noexcept {
    effects_.store(NativeRequestEffects::reported_success);
}
} // namespace tmux_cxx
