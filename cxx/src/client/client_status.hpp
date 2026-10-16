#pragma once

#include "client/client_status_snapshot.hpp"
#include "client/prompt_edit.hpp"

#include <memory>

namespace tmux_cxx {
/** @brief Own one client's prompt, literal message, and presentation freshness. */
class ClientStatus {
  public:
    /** @brief Establish the client-owned lifetime observed weakly by prompt leases. */
    ClientStatus();
    /** @brief Invalidate pending leases without retaining the client through their destruction. */
    ~ClientStatus();
    /** @brief Prevent duplicated ownership of editor and message state. */
    ClientStatus(const ClientStatus &) = delete;
    /** @brief Prevent replacing a live status owner through copying. */
    ClientStatus &operator=(const ClientStatus &) = delete;
    /** @brief Open an empty prompt and dismiss feedback; an existing editor returns empty success.
     */
    Result<std::optional<PromptEdit>> begin_prompt(commands::CommandContext context);
    /** @brief Edit and complete one prompt while retaining its decision for the owning command. */
    Result<PromptKeyResult> handle_prompt_key(key_table::KeyCode key, PromptHistory &history);
    /** @brief Close a pending edit while preserving any overlaid message. */
    bool clear_prompt();
    /** @brief Report whether editing currently owns this client's input. */
    bool has_prompt() const noexcept;
    /** @brief Replace literal feedback within 4 KiB; invalid UTF-8 or excess bytes preserve state.
     */
    Result<bool> show_message(std::string_view message);
    /** @brief Retain bounded error context, replacing invalid UTF-8 bytes with visible question
     * marks. */
    Result<bool> show_error(const TmuxError &error);
    /** @brief Dismiss feedback and reveal the retained prompt or current pane view. */
    bool clear_message();
    /** @brief Copy the visible status owner and its lifetime-wide presentation revision. */
    ClientStatusSnapshot snapshot() const;

  private:
    std::shared_ptr<ClientStatusState>
        state_; ///< Sole durable owner; prompt leases observe weakly.
};
} // namespace tmux_cxx
