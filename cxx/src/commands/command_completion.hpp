#pragma once

#include <memory>
#include <utility>

namespace tmux_cxx::commands {
/** @brief Describe retirement of one admission and its descendants, independently of success. */
enum class CommandCompletionState {
    pending,  ///< Commands or accepted descendants remain in the queue.
    finished, ///< Every item retired, including any pruned after command failure.
    cancelled ///< Queue clearing or destruction discarded unfinished work.
};

/** @brief Observe one completion root without retaining its queue, commands, or server.
 * @details Access remains serialized with queue execution; this is not a cross-thread future.
 */
class CommandCompletion {
  public:
    /** @brief Report root retirement, or cancellation after moving this observation away. */
    CommandCompletionState state() const noexcept {
        return state_ ? *state_ : CommandCompletionState::cancelled;
    }
    /** @brief Compare root identity independently of current completion state. */
    bool operator==(const CommandCompletion &) const = default;

  private:
    friend class CommandQueue;
    friend struct CommandInvocation;
    /** @brief Retain a read-only observation of the queue-owned completion value. */
    explicit CommandCompletion(std::shared_ptr<const CommandCompletionState> state) noexcept
        : state_(std::move(state)) {}
    std::shared_ptr<const CommandCompletionState> state_; ///< Shared value, never queue ownership.
};
} // namespace tmux_cxx::commands
