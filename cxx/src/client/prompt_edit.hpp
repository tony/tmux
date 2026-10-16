#pragma once

#include "commands/command_context.hpp"

#include <memory>
#include <optional>
#include <string>
#include <variant>

namespace tmux_cxx {
class ClientStatus;
struct ClientStatusState;
struct PromptEditCompletion;

/** @brief Transfer accepted command text and its captured targets without borrowing the editor. */
struct PromptSubmission {
    std::string text;                 ///< Accepted UTF-8, including a possible empty command.
    commands::CommandContext context; ///< Owned identities revalidated when commands execute.
};
/** @brief Report an explicit editing cancellation without inventing accepted command text. */
struct PromptCancellation {};
using PromptDecision = std::variant<PromptSubmission, PromptCancellation>;
///< An accepted submission or an explicit user cancellation.

/** @brief Own one prompt completion while weakly observing its client status lifetime. */
class PromptEdit {
  public:
    /** @brief Cancel this lease's matching editor without affecting any replacement. */
    ~PromptEdit();
    /** @brief Transfer the completion and cancellation obligation without duplicating it. */
    PromptEdit(PromptEdit &&other) noexcept;
    /** @brief Cancel the prior editor before adopting another lease's obligation. */
    PromptEdit &operator=(PromptEdit &&other) noexcept;
    /** @brief Prevent duplicated prompt completion ownership. */
    PromptEdit(const PromptEdit &) = delete;
    /** @brief Prevent copying a prompt cancellation obligation. */
    PromptEdit &operator=(const PromptEdit &) = delete;
    /** @brief Return pending or one owned decision; closure and repeated consumption are errors.
     * @details Requires serialized server access; owner destruction or explicit closure returns
     * closed, and repeated consumption returns invalid_argument.
     */
    Result<std::optional<PromptDecision>> take();

  private:
    friend class ClientStatus;
    /** @brief Retain one completion without extending its client's status lifetime. */
    PromptEdit(std::shared_ptr<PromptEditCompletion> completion,
               std::weak_ptr<ClientStatusState> owner) noexcept;
    /** @brief Release only a matching active editor while its client status still exists. */
    void release() noexcept;
    std::shared_ptr<PromptEditCompletion>
        completion_;                         ///< Owned decision, independent of the client.
    std::weak_ptr<ClientStatusState> owner_; ///< Non-owning editor and presentation lifetime.
};
} // namespace tmux_cxx
