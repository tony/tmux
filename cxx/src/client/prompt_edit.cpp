#include "client/prompt_edit.hpp"

#include "client/client_status_state.hpp"

#include <utility>

namespace tmux_cxx {
PromptEdit::PromptEdit(std::shared_ptr<PromptEditCompletion> completion,
                       std::weak_ptr<ClientStatusState> owner) noexcept
    : completion_(std::move(completion)), owner_(std::move(owner)) {}
PromptEdit::~PromptEdit() { release(); }
PromptEdit::PromptEdit(PromptEdit &&other) noexcept = default;
PromptEdit &PromptEdit::operator=(PromptEdit &&other) noexcept {
    if (this != &other) {
        release();
        completion_ = std::move(other.completion_);
        owner_ = std::move(other.owner_);
    }
    return *this;
}

void PromptEdit::release() noexcept {
    if (completion_) {
        if (const auto owner = owner_.lock())
            owner->finish_prompt(completion_.get(), PromptEditPhase::closed);
    }
}

Result<std::optional<PromptDecision>> PromptEdit::take() {
    if (!completion_ || owner_.expired())
        return std::unexpected(TmuxError{TmuxErrorCode::closed, "prompt owner is closed"});
    if (auto *decision = std::get_if<PromptDecision>(&completion_->value)) {
        std::optional<PromptDecision> result{std::move(*decision)};
        completion_->value = PromptEditPhase::taken;
        return result;
    }
    const auto phase = std::get<PromptEditPhase>(completion_->value);
    if (phase == PromptEditPhase::pending)
        return std::optional<PromptDecision>{};
    if (phase == PromptEditPhase::taken)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "prompt decision already taken"});
    return std::unexpected(TmuxError{TmuxErrorCode::closed, "prompt editor is closed"});
}
} // namespace tmux_cxx
