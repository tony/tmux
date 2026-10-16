#pragma once

#include "hook/hook_invocation.hpp"

#include <span>
#include <vector>

namespace tmux_cxx {
inline constexpr std::size_t hook_diagnostic_count_limit = 64;
///< Maximum retained hook failures independent of primary outcomes.
inline constexpr std::size_t hook_diagnostic_byte_limit = 128U * 1024U;
///< Maximum retained hook and error text, including terminators.
/** @brief Associate a hook failure with triggering facts without implying rollback. */
struct HookDiagnostic {
    HookInvocation invocation; ///< Triggering facts remain available after queue retirement.
    TmuxError error;           ///< Admission, selection, or command execution failure.
};
/** @brief Retain bounded hook failures independently of startup causes and primary outcomes. */
class HookDiagnostics {
  public:
    /** @brief Copy one bounded failure or count its loss without replacing earlier evidence. */
    void retain(const HookInvocation &invocation, TmuxError error);
    /** @brief Retain a hook failure on its server without changing the primary operation result. */
    static void record(Server &server, const HookInvocation &invocation, TmuxError error);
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
