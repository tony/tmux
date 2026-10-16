#pragma once

#include "hook/hook_event.hpp"

#include <span>
#include <vector>

namespace tmux_cxx {
inline constexpr std::size_t hook_diagnostic_count_limit = 64;
///< Maximum retained post-mutation hook failures.
inline constexpr std::size_t hook_diagnostic_byte_limit = 128U * 1024U;
///< Maximum retained event and error text, including terminators.
/** @brief Associate a hook failure with committed subject facts without implying rollback. */
struct HookDiagnostic {
    HookEvent event; ///< Copied event facts remain available after queue retirement.
    TmuxError error; ///< Admission, selection, or command execution failure.
};
/** @brief Retain bounded hook failures independently of startup causes and primary outcomes. */
class HookDiagnostics {
  public:
    /** @brief Copy one bounded failure or count its loss without replacing earlier evidence. */
    void retain(const HookEvent &event, TmuxError error);
    /** @brief Borrow retained failures until the next admission or server destruction. */
    std::span<const HookDiagnostic> records() const noexcept { return records_; }
    /** @brief Report discarded diagnostic count, saturating if the counter is exhausted. */
    std::uint64_t discarded() const noexcept { return discarded_; }

  private:
    std::vector<HookDiagnostic> records_; ///< Failures in observation order.
    std::size_t bytes_ = 0;               ///< Retained string bytes and terminators.
    std::uint64_t discarded_ = 0;         ///< Failures omitted by retention limits.
};
} // namespace tmux_cxx
