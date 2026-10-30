#pragma once

#include "commands/command_list.hpp"
#include "configuration/source_file_diagnostic.hpp"
#include "hook/hook_event.hpp"

#include <list>

namespace tmux_cxx::commands {
inline constexpr std::size_t command_queue_item_limit = 256;
///< Maximum queued commands, callbacks, events, and ordered errors, including a suspended head.
inline constexpr std::size_t command_queue_byte_limit = 256U * 1024U;
///< Maximum admitted command, callback, diagnostic, and captured-event payload bytes.

using CommandCallback = std::move_only_function<Result<CommandReply>(CommandInvocation &)>;
///< Move-owned queue work with ordinary insertion and suspension, without a stock command identity.

/** @brief Distinguish startup, submitted commands, and independently completed event hooks. */
enum class CommandSource {
    startup,   ///< Group carried by the packed startup command.
    submitted, ///< Later group received through a command input route.
    hook       ///< Server-owned event and its selected hook members.
};
/** @brief Distinguish first invocation from operation-owned continuation completion. */
enum class CommandQueueEventKind {
    fired,                  ///< Initial command result or ordered preparation error.
    resumed,                ///< Completed operation-owned continuation without another invocation.
    source_file_read_error, ///< Deferred acquisition error without a command guard or group
                            ///< pruning.
    source_file_configuration_error, ///< Deferred configuration cause without a command guard.
    hook_event,                      ///< Ordered hook selection without a client command guard.
    callback                         ///< Initial or resumed callback without a command guard.
};

/** @brief Transfer one command result to its protocol adapter exactly once. */
struct CommandQueueEvent {
    CommandSource source;           ///< Input origin used by the adapter's guard flags.
    CommandQueueEventKind kind;     ///< Initial execution or resumed completion.
    Result<CommandOutcome> outcome; ///< Successful output or a recoverable command failure.
    bool list_finished; ///< The original admission and all inserted descendants have retired.
    CommandLocation location{}; ///< Definition origin for clientless configuration diagnostics.
    std::shared_ptr<const HookInvocation>
        hook{}; ///< Triggering facts for hook diagnostics and completion.
};

/** @brief Own bounded ordered commands, independent admission contexts, and deferred child lists.
 */
class CommandQueue {
  public:
    /** @brief Start an empty client queue without external resource ownership. */
    CommandQueue() = default;
    /** @brief Release commands and pending resources before their admission contexts. */
    ~CommandQueue() { clear(); }
    /** @brief Prevent copying client-specific command and continuation ownership. */
    CommandQueue(const CommandQueue &) = delete;
    /** @brief Prevent assigning duplicate client queue ownership. */
    CommandQueue &operator=(const CommandQueue &) = delete;
    /** @brief Prepare independent requests and copy their context before atomic bounded admission.
     */
    Result<void> enqueue(const CommandList &list, CommandContext context, CommandSource source);
    /** @brief Admit ordered lists atomically with one context and their original failure groups.
     */
    Result<void> enqueue(std::span<const CommandList> lists, CommandContext context,
                         CommandSource source);
    /** @brief Admit atomically and observe this root independently of other queued submissions. */
    Result<CommandCompletion> enqueue_observed(const CommandList &list, CommandContext context,
                                               CommandSource source);
    /** @brief Observe all members and inserted descendants as one atomic admission. */
    Result<CommandCompletion> enqueue_observed(std::span<const CommandList> lists,
                                               CommandContext context, CommandSource source);
    /** @brief Admit one ordered preparation error without discarding earlier submissions. */
    Result<void> enqueue_error(TmuxError error, CommandSource source);
    /** @brief Admit move-owned work at the FIFO tail and observe it with every inserted descendant.
     * @details Charge captured payloads, including continuation-owned bytes, in @p retained_bytes.
     * Empty callbacks and capacity overflow reject before invocation or publication.
     */
    Result<CommandCompletion> enqueue_callback(CommandCallback callback, std::size_t retained_bytes,
                                               CommandContext context, CommandSource source);
    /** @brief Append one event as its own bounded root without joining the triggering admission. */
    Result<void> enqueue(HookEvent event);
    /** @brief Execute or resume one head, publishing accepted children before retirement or
     * failure.
     * @details Escaping exceptions retain accepted children, prune the failed group, and propagate.
     */
    std::optional<CommandQueueEvent> advance_one(Server &server,
                                                 const CommandCatalog *catalog = nullptr);
    /** @brief Cancel pending ownership and discard unstarted commands without reversing effects.
     * @pre Call between execution turns, never from a running command or continuation.
     */
    void clear() noexcept;
    /** @brief Report whether the head awaits its operation-owned continuation. */
    bool waiting() const noexcept { return !items_.empty() && items_.front().pending.has_value(); }
    /** @brief Report prepared work that can fire without resuming a suspended head. */
    bool has_runnable_work() const noexcept { return !items_.empty() && !waiting(); }
    /** @brief Suppress generated events only during this queue's active hook execution turn. */
    bool suppresses_hook_events() const noexcept {
        return turn_ && turn_->head->admission->context.hook != nullptr;
    }
    /** @brief Report whether this ready head needs an initial command guard. */
    bool needs_command_guard() const noexcept {
        return has_runnable_work() &&
               (std::holds_alternative<PreparedCommand>(items_.front().work) ||
                std::holds_alternative<TmuxError>(items_.front().work));
    }
    /** @brief Report whether this client has no queued command or ordered error. */
    bool empty() const noexcept { return items_.empty(); }
    /** @brief Check capacity without reserving it; include context, payloads, and accepted
     * children. */
    bool has_capacity(std::size_t items, std::size_t bytes) const noexcept;
    /** @brief Return the suspended operation's optional readiness deadline. */
    std::optional<CommandClock::time_point> next_deadline() const noexcept {
        return waiting() ? items_.front().pending->deadline : std::nullopt;
    }

  private:
    friend struct CommandInvocation;
    /** @brief Retain one copied context independently of item adjacency and failure grouping. */
    struct Admission {
        CommandContext context; ///< Mutable execution context shared only within this admission.
        CommandSource source;   ///< Origin inherited by this admission's inserted descendants.
        std::size_t remaining_items;                    ///< Direct items retaining this context.
        std::list<Admission>::iterator completion_root; ///< Original submission's retained owner.
        std::size_t outstanding_items; ///< Root-only count including every inserted descendant.
        std::shared_ptr<CommandCompletionState>
            completion{}; ///< Allocated only for observed roots.
        std::size_t hook_bytes =
            0; ///< Hook text charged to the root until its last descendant retires.
    };
    /** @brief Own one command or diagnostic and retire its suspension before its context. */
    struct Item {
        std::list<Admission>::iterator admission; ///< Stable owner of this item's mutable context.
        CommandGroupId group; ///< Definition failure identity, independent of admission ownership.
        std::variant<PreparedCommand, CommandCallback, TmuxError,
                     configuration::SourceFileDiagnostic, std::shared_ptr<const HookEvent>>
            work;
        ///< Command, callback, ordered error, sourced-file cause, or committed hook event.
        std::size_t
            retained_bytes; ///< Retained request, inspectable argument, or diagnostic text charge.
        std::optional<PendingCommand> pending; ///< Suspension alongside consumed command metadata.
        CommandLocation
            location{}; ///< Owned source label and physical line, absent for submitted text.
        std::optional<std::list<Item>::iterator> insertion_tail = std::nullopt;
        ///< Last accepted child, stable while this head remains suspended.
    };
    /** @brief Prepare owner and item nodes privately before allocation-free publication. */
    struct Batch {
        std::list<Admission> admissions; ///< Context owners retained before their borrowing items.
        std::list<Item> items;           ///< Fully prepared commands awaiting publication.
        std::size_t retained_bytes = 0;  ///< Byte reservation for the complete accepted batch.
    };
    /** @brief Stage ordered child batches while guarding one nonreentrant execution turn. */
    struct Turn {
        /** @brief Bind insertion and reject recursive advancement until this turn returns. */
        Turn(CommandQueue &queue, std::list<Item>::iterator head) noexcept;
        /** @brief Release the invocation-only insertion binding, including during unwinding. */
        ~Turn();
        /** @brief Prevent copying a live execution and its private staged ownership. */
        Turn(const Turn &) = delete;
        /** @brief Prevent replacing a live execution binding through assignment. */
        Turn &operator=(const Turn &) = delete;
        CommandQueue &queue;            ///< Queue borrowed only for the active execution turn.
        std::list<Item>::iterator head; ///< Stable insertion anchor until accepted batches publish.
        Batch staged; ///< Accepted batches in request order, included in admission bounds.
    };
    /** @brief Bound all lists before preparing requests with one shared admission context. */
    Result<Batch> prepare(std::span<const CommandList> lists, CommandContext context,
                          CommandSource source);
    /** @brief Publish a complete admission with an optional externally observed completion value.
     */
    Result<void> admit(std::span<const CommandList> lists, CommandContext context,
                       CommandSource source,
                       std::shared_ptr<CommandCompletionState> completion = {});
    /** @brief Stage ordered child lists after the executing head without changing published order.
     */
    Result<void> insert(std::span<const CommandList> lists, CommandContext context);
    /** @brief Stage every ungrouped file cause atomically after earlier accepted child batches. */
    Result<void>
    insert_source_file_diagnostics(std::vector<configuration::SourceFileDiagnostic> diagnostics);
    /** @brief Publish accepted children after their head without allocation or new admission
     * checks.
     */
    void publish(Turn &turn) noexcept;
    /** @brief Retire one item's resources and release contexts after their final dependent item. */
    bool retire(std::list<Item>::iterator item) noexcept;
    /** @brief Retire an ungrouped head or prune its definition group while retaining independent
     * descendants.
     */
    bool discard_failed_group() noexcept;
    /** @brief Execute one item while leaving hook diagnostic observation to the queue boundary. */
    std::optional<CommandQueueEvent> advance_head(Server &server, const CommandCatalog *catalog);
    /** @brief Insert a declared hook before the command's staged children, retaining failures
     * separately. */
    void insert_after_hook(const PreparedCommand &command, CommandInvocation &invocation);
    std::list<Admission>
        admissions_; ///< Stable context owners, including retained completion roots.
    std::list<Item>
        items_; ///< Execution order independent of admission and failure-group ownership.
    Turn *turn_ = nullptr;       ///< Borrowed active turn; absent outside execution or resumption.
    std::size_t item_count_ = 0; ///< Published commands and diagnostics not yet retired.
    std::size_t retained_bytes_ = 0; ///< Bytes charged to all published items.
};
} // namespace tmux_cxx::commands
