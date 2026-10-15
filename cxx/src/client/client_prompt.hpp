#pragma once

#include "commands/command_context.hpp"

#include <tmux_cxx/key_table/key_code.hpp>

#include <cstddef>
#include <string>

namespace tmux_cxx {
class PromptHistory;

/** @brief Distinguish editing changes from a prompt's one terminal decision. */
enum class PromptKeyResult { unchanged, changed, accepted, cancelled };

/** @brief Copy literal prompt text with a UTF-8 byte cursor independent of display columns. */
struct ClientPromptSnapshot {
    std::string label;  ///< Literal prefix, separate from editable text.
    std::string text;   ///< Owned valid UTF-8 command text.
    std::size_t cursor; ///< Scalar-boundary byte offset within text, including its end.
};

/** @brief Own one client's command edit and captured targets without executing commands. */
class ClientPrompt {
  public:
    /** @brief Open an empty colon prompt with copied identities for later target revalidation. */
    explicit ClientPrompt(commands::CommandContext context);
    /** @brief Edit complete scalars; acceptance records history once and cancellation preserves it.
     * @details A rejected insertion preserves text and cursor; it never requests a key retry.
     */
    Result<PromptKeyResult> handle_key(key_table::KeyCode key, PromptHistory &history);
    /** @brief Copy the current text and byte cursor without borrowing the edit buffer. */
    ClientPromptSnapshot snapshot() const;
    /** @brief Borrow captured target values for this prompt's lifetime; they require revalidation.
     */
    const commands::CommandContext &context() const noexcept;

  private:
    /** @brief Recall an owned history copy, with position zero representing an empty newest edit.
     */
    PromptKeyResult recall_history(std::size_t position, const PromptHistory &history);

    commands::CommandContext context_; ///< Captured client and target identities, never pointers.
    std::string text_;                 ///< Valid UTF-8 command bounded to one command group.
    std::size_t cursor_ = 0;           ///< Scalar-boundary byte offset within text.
    std::size_t history_position_ = 0; ///< Client-local depth into the live shared history.
    bool completed_ = false;           ///< Acceptance or cancellation has already been delivered.
};
} // namespace tmux_cxx
