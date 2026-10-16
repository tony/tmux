#include "client/client_status.hpp"

#include "client/client_status_state.hpp"
#include "text/utf8.hpp"

namespace tmux_cxx {
namespace {
/** @brief Append whole valid scalars within the status bound, replacing each malformed byte. */
void append_error_text(std::string &message, std::string_view input) {
    for (std::size_t offset = 0; offset < input.size();) {
        const auto byte = static_cast<unsigned char>(input[offset]);
        const std::size_t count = byte < 0x80 ? 1 : byte < 0xe0 ? 2 : byte < 0xf0 ? 3 : 4;
        const auto scalar = input.substr(offset, count);
        const bool valid = scalar.size() == count && text::valid_utf8(scalar);
        const auto width = valid ? count : 1;
        if (width > client_message_byte_limit - message.size())
            break;
        message.append(valid ? scalar : std::string_view{"?"});
        offset += width;
    }
}
} // namespace

ClientStatus::ClientStatus() : state_(std::make_shared<ClientStatusState>()) {}
ClientStatus::~ClientStatus() = default;

bool ClientStatusState::finish_prompt(const PromptEditCompletion *expected,
                                      PromptEditCompletion::Value result) noexcept {
    if (!prompt || completion.get() != expected)
        return false;
    completion->value = std::move(result);
    prompt.reset();
    completion.reset();
    if (!message)
        ++revision;
    return true;
}

Result<std::optional<PromptEdit>> ClientStatus::begin_prompt(commands::CommandContext context) {
    if (state_->prompt)
        return std::optional<PromptEdit>{};
    auto completion = std::make_shared<PromptEditCompletion>();
    state_->prompt.emplace(context);
    state_->completion = completion;
    state_->message.reset();
    ++state_->revision;
    return std::optional<PromptEdit>{PromptEdit{std::move(completion), state_}};
}

Result<PromptKeyResult> ClientStatus::handle_prompt_key(key_table::KeyCode key,
                                                        PromptHistory &history) {
    if (!state_->prompt)
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument, "client has no prompt"});
    auto result = state_->prompt->handle_key(key, history);
    if (!result)
        return result;
    if (*result == PromptKeyResult::accepted) {
        PromptDecision decision{
            PromptSubmission{state_->prompt->snapshot().text, state_->prompt->context()}};
        state_->finish_prompt(state_->completion.get(), std::move(decision));
    } else if (*result == PromptKeyResult::cancelled) {
        state_->finish_prompt(state_->completion.get(), PromptDecision{PromptCancellation{}});
    } else if (*result == PromptKeyResult::changed && !state_->message) {
        ++state_->revision;
    }
    return result;
}

bool ClientStatus::clear_prompt() {
    return state_->finish_prompt(state_->completion.get(), PromptEditPhase::closed);
}

bool ClientStatus::has_prompt() const noexcept { return state_->prompt.has_value(); }

Result<bool> ClientStatus::show_message(std::string_view message) {
    if (message.size() > client_message_byte_limit || !text::valid_utf8(message))
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "invalid client message"});
    if (state_->message && state_->message->text == message)
        return false;
    state_->message = ClientMessage{std::string(message)};
    ++state_->revision;
    return true;
}

Result<bool> ClientStatus::show_error(const TmuxError &error) {
    std::string message;
    if (!error.operation.empty()) {
        append_error_text(message, error.operation);
        append_error_text(message, ": ");
    }
    append_error_text(message, error.message);
    return show_message(message);
}

bool ClientStatus::clear_message() {
    if (!state_->message)
        return false;
    state_->message.reset();
    ++state_->revision;
    return true;
}

ClientStatusSnapshot ClientStatus::snapshot() const {
    if (state_->message)
        return {state_->revision, *state_->message};
    if (state_->prompt)
        return {state_->revision, state_->prompt->snapshot()};
    return {state_->revision, {}};
}
} // namespace tmux_cxx
