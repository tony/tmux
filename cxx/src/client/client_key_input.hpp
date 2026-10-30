#pragma once

#include "commands/command.hpp"
#include "commands/command_completion.hpp"
#include "key_table/key_table.hpp"
#include "terminal/terminal_key_decoder.hpp"

#include <tmux_cxx/identity.hpp>
#include <tmux_cxx/session/session_prefix_keys.hpp>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace tmux_cxx {
class Server;
class ServerKeyTables;

/** @brief Retain one client's pending prefix and bounded undecided terminal input. */
class ClientKeyInput {
  public:
    /** @brief Discard departed input without reusing identities retained by old queue callbacks. */
    void clear() noexcept;
    /** @brief Retain a selected table object independently of later name removal or recreation. */
    void select_table(std::shared_ptr<key_table::KeyTable> table) noexcept;
    /** @brief Borrow the selected object's identity for server-side removal and reset. */
    const key_table::KeyTable *selected_table() const noexcept;
    /** @brief Decode and admit bounded keys before resolving their bindings or targets. */
    Result<void> admit_keys(Server &server, ClientId client,
                            TerminalKeyDecoder::Clock::time_point now);
    /** @brief Edit the active prompt immediately, including bytes already admitted to its queue. */
    Result<void> edit_prompt(Server &server, ClientId client,
                             TerminalKeyDecoder::Clock::time_point now);
    /** @brief Claim a pending command root without replacing another root that still owns input. */
    bool retain_input_until(commands::CommandCompletion completion) noexcept;
    /** @brief Report whether this client's admitted command group still retains input ownership. */
    bool commands_pending() const noexcept;
    /** @brief Return remaining space for bytes read from the client's terminal descriptor. */
    std::size_t read_capacity() const;
    /** @brief Append terminal bytes without discarding earlier input when the buffer is full. */
    Result<void> append(std::string_view bytes);
    /** @brief Reset the per-turn allowance while retaining queued bytes and key-table state. */
    void begin_routing_turn();
    /** @brief Report retained keys that can resume after a budget or prompt ownership transition.
     */
    bool routing_deferred(bool prompt_active = false) const;
    /** @brief Resume rejected input admission when its required queue capacity becomes available.
     */
    bool admission_ready(const commands::CommandQueue &queue) const;
    /** @brief Report whether the latest routing call consumed a permanently rejected matched key.
     */
    bool failed_action_consumed() const;
    /** @brief Return the pending key deadline without advertising completed backpressured keys. */
    std::optional<TerminalKeyDecoder::Clock::time_point>
    next_key_deadline(bool prompt_active = false) const;
    /** @brief Route a bounded span against one resolved target, returning before target or input
     * ownership changes.
     * @details Ordered callers bound byte_limit to one contiguous admission batch.
     * Absent capacity discards unbound program bytes; zero capacity retains them for retry.
     */
    Result<key_table::KeyBindingEffect>
    route_pending(Server &server, ClientId client, ClientSelection selection,
                  const SessionPrefixKeys &prefix_keys,
                  std::optional<std::size_t> program_input_capacity, ServerKeyTables &key_tables,
                  std::string_view pane_table = "root",
                  TerminalKeyDecoder::Clock::time_point now = TerminalKeyDecoder::Clock::now(),
                  commands::CommandInvocation *ordered_command = nullptr,
                  std::size_t byte_limit = maximum_pending_bytes);

  private:
    /** @brief Identify decoded input whose bytes remain accessible to the client's prompt. */
    struct QueuedKey {
        std::uint64_t identity;     ///< Never reused during this client's lifetime.
        std::uint64_t batch;        ///< Consecutive admissions with no intervening queue work.
        DecodedTerminalKey decoded; ///< Complete key metadata, independent of the suffix decoder.
        std::optional<commands::CommandCompletion> completion; ///< Cancellation observation only.
    };
    /** @brief Resolve current attachment state and retry only effect-free external backpressure. */
    static Result<std::optional<commands::CommandOutcome>>
    advance_key(commands::CommandInvocation &invocation, ClientId client, std::uint64_t identity);
    /** @brief Resolve the live attachment before executing one bounded span of retained input. */
    Result<key_table::KeyBindingEffect> route_client(Server &server, ClientId client,
                                                     TerminalKeyDecoder::Clock::time_point now,
                                                     commands::CommandInvocation *ordered_command,
                                                     std::size_t byte_limit);
    /** @brief Apply table selection, prefix precedence, and root fallback before admitting a
     * matched body. */
    Result<std::optional<key_table::KeyBindingEffect>>
    route_binding(ServerKeyTables &tables, const SessionPrefixKeys &prefix_keys,
                  std::optional<key_table::KeyCode> key, std::string_view pane_table,
                  key_table::KeyBindingInvocation &invocation);
    /** @brief Consume exact recorded spans without resetting an incomplete suffix's decoder. */
    void consume(std::size_t bytes);
    /** @brief Retire cancelled admissions before their buffered bytes can be interpreted again. */
    void discard_cancelled();
    static constexpr std::size_t maximum_pending_bytes = 65536; ///< Per-client input bound.
    static constexpr std::size_t maximum_routing_steps = 64; ///< Decisions per client daemon turn.
    static constexpr std::string_view root_table = "root";   ///< Default passthrough table.
    static constexpr std::string_view prefix_table = "prefix"; ///< One-shot command table.
    std::shared_ptr<key_table::KeyTable>
        selected_table_; ///< Selected identity, never a name alias.
    bool failed_action_consumed_ =
        false;                   ///< Distinguish consumed action failures from broken routes.
    TerminalKeyDecoder decoder_; ///< Front-token metadata retained independently of raw bytes.
    std::string pending_bytes_;  ///< All unconsumed bytes, including the admitted prefix.
    std::deque<QueuedKey> queued_keys_;   ///< Metadata for the admitted raw prefix.
    std::size_t admitted_bytes_ = 0;      ///< Bytes preceding the suffix owned by decoder_.
    std::uint64_t next_key_identity_ = 1; ///< Monotonic across departure and reattachment.
    std::optional<std::size_t> blocked_key_charge_;
    ///< Exact charge of the next decoded key rejected by queue capacity.
    std::size_t remaining_routing_steps_ = maximum_routing_steps; ///< Shared across target changes.
    std::size_t remaining_admission_steps_ = maximum_routing_steps;
    ///< Decoder admissions per readiness turn, independent of later callback execution.
    std::optional<commands::CommandCompletion>
        command_completion_; ///< Observed root, never queue ownership.
    bool command_progress_deferred_ = false;
    ///< Retained keys awaiting an editor or root transition, distinct from an incomplete key.
    bool first_key_in_turn_ = true; ///< Dismiss old feedback without hiding errors from this burst.
};
} // namespace tmux_cxx
