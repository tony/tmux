#pragma once

#include "commands/command_completion.hpp"
#include "key_table/key_table_catalog.hpp"
#include "terminal/terminal_key_decoder.hpp"

#include <tmux_cxx/identity.hpp>
#include <tmux_cxx/session/session_prefix_keys.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace tmux_cxx {
class Server;

/** @brief Retain one client's pending prefix and bounded undecided terminal input. */
class ClientKeyInput {
  public:
    /** @brief Claim a pending prompt root without replacing another root that still owns input. */
    bool hold_prompt_commands(commands::CommandCompletion completion) noexcept;
    /** @brief Report whether this client's prompt command group still retains input ownership. */
    bool prompt_commands_pending() const noexcept;
    /** @brief Return remaining space for bytes read from the client's terminal descriptor. */
    std::size_t read_capacity() const;
    /** @brief Append terminal bytes without discarding earlier input when the buffer is full. */
    Result<void> append(std::string_view bytes);
    /** @brief Reset the per-turn allowance while retaining queued bytes and key-table state. */
    void begin_routing_turn();
    /** @brief Report retained keys that can resume after a budget or prompt ownership transition.
     */
    bool routing_deferred(bool prompt_active = false) const;
    /** @brief Report whether the latest routing call consumed a permanently rejected matched key.
     */
    bool failed_action_consumed() const;
    /** @brief Return the pending key deadline without advertising completed backpressured keys. */
    std::optional<TerminalKeyDecoder::Clock::time_point>
    next_key_deadline(bool prompt_active = false) const;
    /** @brief Route controls despite closed program input; defer passthrough only while accepting
     * input lacks capacity.
     *
     * Absent capacity discards unbound program bytes; zero capacity retains them for retry.
     * Input admission, selection, pane-mode, or layout changes return before the retained suffix.
     */
    Result<key_table::KeyBindingEffect> route_pending(
        Server &server, ClientId client, ClientSelection selection,
        const SessionPrefixKeys &prefix_keys, std::optional<std::size_t> program_input_capacity,
        const key_table::KeyTableCatalog &key_tables, std::string_view pane_table = "root",
        TerminalKeyDecoder::Clock::time_point now = TerminalKeyDecoder::Clock::now(),
        const commands::CommandCatalog *command_catalog = nullptr);

  private:
    static constexpr std::size_t maximum_pending_bytes = 65536; ///< Per-client input bound.
    static constexpr std::size_t maximum_routing_steps = 64; ///< Decisions per client daemon turn.
    static constexpr std::string_view root_table = "root";   ///< Default passthrough table.
    static constexpr std::string_view prefix_table = "prefix"; ///< One-shot command table.
    bool prefix_pending_ = false; ///< A consumed prefix selects the next one-shot command key.
    bool failed_action_consumed_ =
        false;                   ///< Distinguish consumed action failures from broken routes.
    TerminalKeyDecoder decoder_; ///< Front-token metadata retained independently of raw bytes.
    std::string pending_bytes_;  ///< Ordered bytes not yet consumed or admitted.
    std::size_t remaining_routing_steps_ = maximum_routing_steps; ///< Shared across target changes.
    std::optional<commands::CommandCompletion>
        prompt_commands_; ///< Observed root, never queue ownership.
    bool prompt_progress_deferred_ = false;
    ///< Retained keys awaiting an editor or root transition, distinct from an incomplete key.
    bool first_key_in_turn_ = true; ///< Dismiss old feedback without hiding errors from this burst.
};
} // namespace tmux_cxx
