#pragma once

#include "commands/command_list.hpp"

#include <deque>

namespace tmux_cxx::commands {
inline constexpr std::size_t command_queue_item_limit = 256;
///< Maximum queued commands and ordered errors, including a suspended head.
inline constexpr std::size_t command_queue_byte_limit = 256U * 1024U;
///< Maximum retained argument and ordered-error text bytes for one client.

/** @brief Distinguish startup groups from later submitted command groups. */
enum class CommandSource {
    startup,  ///< Group carried by the packed startup command.
    submitted ///< Later group received through a command input route.
};
/** @brief Distinguish first invocation from operation-owned continuation completion. */
enum class CommandQueueEventKind {
    fired,  ///< Initial command result or ordered preparation error.
    resumed ///< Completed operation-owned continuation without another invocation.
};

/** @brief Transfer one command result to its protocol adapter exactly once. */
struct CommandQueueEvent {
    CommandSource source;           ///< Input origin used by the adapter's guard flags.
    CommandQueueEventKind kind;     ///< Initial execution or resumed completion.
    Result<CommandOutcome> outcome; ///< Successful output or a recoverable command failure.
    bool list_finished; ///< This group completed or its remaining commands were discarded.
};

/** @brief Own bounded command admissions, their contexts, and one suspended head. */
class CommandQueue {
  public:
    /** @brief Start an empty client queue without external resource ownership. */
    CommandQueue() = default;
    /** @brief Release prepared requests and any operation-owned suspension. */
    ~CommandQueue() = default;
    /** @brief Prevent copying client-specific command and continuation ownership. */
    CommandQueue(const CommandQueue &) = delete;
    /** @brief Prevent assigning duplicate client queue ownership. */
    CommandQueue &operator=(const CommandQueue &) = delete;
    /** @brief Copy invocation context and prepare independent requests before atomic bounded
     * admission.
     */
    Result<void> enqueue(const CommandList &list, CommandContext context, CommandSource source);
    /** @brief Admit one ordered preparation error without discarding earlier submissions. */
    Result<void> enqueue_error(TmuxError error, CommandSource source);
    /** @brief Execute or resume one head against its owned context without blocking other queues.
     */
    std::optional<CommandQueueEvent> advance_one(Server &server);
    /** @brief Cancel pending ownership and discard all unstarted commands without reversing
     * effects. */
    void clear() noexcept;
    /** @brief Report whether the head awaits its operation-owned continuation. */
    bool waiting() const noexcept { return pending_.has_value(); }
    /** @brief Report prepared work that can fire without resuming a suspended head. */
    bool has_runnable_work() const noexcept { return !groups_.empty() && !pending_; }
    /** @brief Report whether this client has no queued command or ordered error. */
    bool empty() const noexcept { return groups_.empty(); }
    /** @brief Return the suspended operation's optional readiness deadline. */
    std::optional<CommandClock::time_point> next_deadline() const noexcept {
        return pending_ ? pending_->deadline : std::nullopt;
    }

  private:
    /** @brief Retain one group or one ordered error with independent removal accounting. */
    struct Group {
        std::deque<PreparedCommand> commands; ///< Independently owned requests, empty for an error.
        std::optional<TmuxError> error;       ///< Preparation error, absent for a prepared group.
        CommandSource source;        ///< Stable input origin for every event from this group.
        std::size_t remaining_bytes; ///< Argument or error bytes still owned by this group.
        CommandGroupId id;           ///< Parsed failure group; ordered preparation errors use zero.
        CommandContext context; ///< Mutable execution state owned independently by this admission.
    };
    /** @brief Retire one completed command and remove its group only after the final item. */
    bool finish_command();
    /** @brief Discard only the head group and release its remaining admission accounting. */
    void discard_head_group();
    /** @brief Remove this failing definition's later queued executions without affecting other
     * groups. */
    void discard_failed_group();
    std::deque<Group> groups_;              ///< Client-local groups in admission order.
    std::optional<PendingCommand> pending_; ///< Move-owned suspension of the current head command.
    std::size_t item_count_ = 0;            ///< Admitted commands and errors not yet retired.
    std::size_t argument_bytes_ = 0;        ///< Bytes retained by all admitted groups.
};
} // namespace tmux_cxx::commands
