#include "client/client.hpp"

#include "commands/command_queue.hpp"
#include "text/utf8.hpp"

namespace tmux_cxx {
Client::Client(ClientId identity, std::uint64_t admitted_revision)
    : id(identity), revision(admitted_revision),
      command_queue_(std::make_unique<commands::CommandQueue>()) {}

Client::~Client() = default;

Result<void> Client::begin_prompt(commands::CommandContext context) {
    if (prompt_) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "client already has a prompt"});
    }
    prompt_.emplace(std::move(context));
    message_.reset();
    ++status_revision_;
    return {};
}

Result<PromptKeyResult> Client::handle_prompt_key(key_table::KeyCode key, PromptHistory &history) {
    if (!prompt_) {
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument, "client has no prompt"});
    }
    auto result = prompt_->handle_key(key, history);
    if (result && *result == PromptKeyResult::changed && !message_) {
        ++status_revision_;
    }
    return result;
}

bool Client::clear_prompt() {
    if (!prompt_) {
        return false;
    }
    prompt_.reset();
    if (!message_) {
        ++status_revision_;
    }
    return true;
}

Result<bool> Client::show_message(std::string_view message) {
    if (message.size() > client_message_byte_limit || !text::valid_utf8(message)) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "invalid client message"});
    }
    if (message_ && message_->text == message) {
        return false;
    }
    message_ = ClientMessage{std::string(message)};
    ++status_revision_;
    return true;
}

bool Client::clear_message() {
    if (!message_) {
        return false;
    }
    message_.reset();
    ++status_revision_;
    return true;
}

const std::optional<ClientPrompt> &Client::prompt() const noexcept { return prompt_; }

ClientStatusSnapshot Client::status_snapshot() const {
    if (message_) {
        return {status_revision_, *message_};
    }
    if (prompt_) {
        return {status_revision_, prompt_->snapshot()};
    }
    return {status_revision_, {}};
}
} // namespace tmux_cxx
