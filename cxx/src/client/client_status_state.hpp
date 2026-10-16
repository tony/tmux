#pragma once

#include "client/client_status_snapshot.hpp"
#include "client/prompt_edit.hpp"

namespace tmux_cxx {
/** @brief Distinguish pending, consumed, and closed leases from a ready decision value. */
enum class PromptEditPhase { pending, taken, closed };

/** @brief Retain one completion independently of the editor that produced it. */
struct PromptEditCompletion {
    using Value = std::variant<PromptEditPhase, PromptDecision>;
    ///< A non-ready phase or a fully owned ready decision.
    Value value = PromptEditPhase::pending; ///< Exactly one phase or decision at a time.
};

/** @brief Keep weakly observed status state independent of the enclosing client entity address. */
struct ClientStatusState {
    std::optional<ClientPrompt> prompt;   ///< Active edit, independent of the selected pane.
    std::optional<ClientMessage> message; ///< Literal feedback taking precedence over the edit.
    std::uint64_t revision = 0; ///< Visible freshness across editor and message lifetimes.
    std::shared_ptr<PromptEditCompletion> completion; ///< Completion belonging to the active edit.

    /** @brief Complete only the matching editor and preserve any replacement's ownership. */
    bool finish_prompt(const PromptEditCompletion *expected,
                       PromptEditCompletion::Value result) noexcept;
};
} // namespace tmux_cxx
