#include "client/client_key_input.hpp"
#include "client/client.hpp"
#include "client/client_activity.hpp"
#include "server/state.hpp"
#include "session/session_activity.hpp"

#include <tmux_cxx/pane/operations/send_pane_input.hpp>

#include <algorithm>

namespace tmux_cxx {
void ClientKeyInput::clear() noexcept {
    pending_bytes_.clear();
    queued_keys_.clear();
    admitted_bytes_ = 0;
    decoder_.consume();
    prefix_pending_ = false;
    failed_action_consumed_ = false;
    command_completion_.reset();
    command_progress_deferred_ = false;
    blocked_key_charge_.reset();
}

void ClientKeyInput::consume(std::size_t bytes) {
    auto remaining = bytes;
    while (remaining != 0 && !queued_keys_.empty()) {
        const auto count = queued_keys_.front().decoded.byte_count;
        remaining -= count;
        admitted_bytes_ -= count;
        queued_keys_.pop_front();
    }
    if (remaining != 0) {
        decoder_.consume();
        blocked_key_charge_.reset();
    }
    pending_bytes_.erase(0, bytes);
}

void ClientKeyInput::discard_cancelled() {
    for (const auto &key : queued_keys_) {
        if (key.completion &&
            key.completion->state() == commands::CommandCompletionState::cancelled) {
            clear();
            return;
        }
    }
}

bool ClientKeyInput::retain_input_until(commands::CommandCompletion completion) noexcept {
    if (completion.state() != commands::CommandCompletionState::pending ||
        (commands_pending() && *command_completion_ != completion))
        return false;
    command_completion_ = std::move(completion);
    command_progress_deferred_ = true;
    return true;
}

bool ClientKeyInput::commands_pending() const noexcept {
    return command_completion_ &&
           command_completion_->state() == commands::CommandCompletionState::pending;
}

std::size_t ClientKeyInput::read_capacity() const {
    return maximum_pending_bytes - pending_bytes_.size();
}

Result<void> ClientKeyInput::append(std::string_view bytes) {
    if (bytes.size() > read_capacity()) {
        return std::unexpected(
            TmuxError{TmuxErrorCode::backpressure, "client terminal input buffer is full"});
    }
    pending_bytes_.append(bytes);
    return {};
}

void ClientKeyInput::begin_routing_turn() {
    discard_cancelled();
    remaining_routing_steps_ = maximum_routing_steps;
    remaining_admission_steps_ = maximum_routing_steps;
    first_key_in_turn_ = true;
}

bool ClientKeyInput::routing_deferred(bool prompt_active) const {
    if (!pending_bytes_.empty() && command_progress_deferred_ && !commands_pending())
        return true;
    if (!prompt_active && pending_bytes_.size() > admitted_bytes_ && !blocked_key_charge_ &&
        remaining_admission_steps_ == 0)
        return true;
    if (!prompt_active && !queued_keys_.empty())
        return false;
    if (commands_pending() && !prompt_active)
        return false;
    return !pending_bytes_.empty() && (remaining_routing_steps_ == 0 || command_progress_deferred_);
}

bool ClientKeyInput::failed_action_consumed() const { return failed_action_consumed_; }

std::optional<TerminalKeyDecoder::Clock::time_point>
ClientKeyInput::next_key_deadline(bool prompt_active) const {
    if ((commands_pending() && !prompt_active && queued_keys_.empty()) || blocked_key_charge_)
        return std::nullopt;
    return decoder_.next_deadline();
}

Result<key_table::KeyBindingEffect> ClientKeyInput::route_pending(
    Server &server, ClientId client, ClientSelection selection,
    const SessionPrefixKeys &prefix_keys, std::optional<std::size_t> program_input_capacity,
    const key_table::KeyTableCatalog &key_tables, std::string_view pane_table,
    TerminalKeyDecoder::Clock::time_point now, commands::CommandInvocation *ordered_command,
    std::size_t byte_limit) {
    failed_action_consumed_ = false;
    const auto entry = server.state_->clients.find(client);
    auto *status = entry == server.state_->clients.end() ? nullptr : &entry->second->status;
    std::optional<commands::CommandCompletion> executing_root;
    if (ordered_command) {
        auto completion = ordered_command->completion();
        if (!completion)
            return std::unexpected(completion.error());
        executing_root = std::move(*completion);
    }
    if (commands_pending() && (!status || !status->has_prompt()) &&
        (!executing_root || *executing_root != *command_completion_)) {
        command_progress_deferred_ = true;
        return key_table::KeyBindingEffect::client_selection_unchanged;
    }
    command_progress_deferred_ = false;
    if (!commands_pending()) {
        if (command_completion_)
            first_key_in_turn_ = true;
        command_completion_.reset();
    }
    /** @brief Consume accepted keys once while updating their original session's activity. */
    const auto consume_key = [&](std::size_t count) {
        SessionActivity::record(server, selection.session);
        ClientActivity::record(server, client);
        consume(count);
        byte_limit -= count;
    };
    byte_limit = std::min(byte_limit, pending_bytes_.size());
    while (byte_limit != 0) {
        if (remaining_routing_steps_ == 0) {
            return key_table::KeyBindingEffect::client_selection_unchanged;
        }
        const auto decoded =
            queued_keys_.empty()
                ? decoder_.peek(std::string_view(pending_bytes_).substr(0, byte_limit), now)
                : queued_keys_.front().decoded;
        if (decoded.status == TerminalKeyStatus::pending) {
            return key_table::KeyBindingEffect::client_selection_unchanged;
        }
        if (decoded.byte_count > byte_limit)
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                             "client input limit splits a decoded key"});
        if (status && first_key_in_turn_)
            status->clear_message();
        first_key_in_turn_ = false;
        if (status && status->has_prompt()) {
            const auto edited =
                decoded.key ? status->handle_prompt_key(*decoded.key, server.state_->prompt_history)
                            : Result<PromptKeyResult>{PromptKeyResult::unchanged};
            --remaining_routing_steps_;
            consume_key(decoded.byte_count);
            if (!edited) {
                failed_action_consumed_ = true;
                return std::unexpected(edited.error());
            }
            if (*edited == PromptKeyResult::accepted || *edited == PromptKeyResult::cancelled) {
                command_progress_deferred_ = true;
                return key_table::KeyBindingEffect::client_prompt_changed;
            }
            continue;
        }
        if (!prefix_pending_ && decoded.key && prefix_keys.contains(*decoded.key)) {
            --remaining_routing_steps_;
            consume_key(decoded.byte_count);
            prefix_pending_ = true;
            continue;
        }
        const bool was_prefix = prefix_pending_;
        const auto selected_table = was_prefix ? prefix_table : pane_table;
        prefix_pending_ = false;
        key_table::KeyBindingInvocation invocation{server, client, selection, prefix_keys.prefix};
        invocation.command_catalog = ordered_command ? ordered_command->command_catalog : nullptr;
        invocation.ordered_command = ordered_command;
        Result<std::optional<key_table::KeyBindingEffect>> binding =
            std::optional<key_table::KeyBindingEffect>{};
        if (decoded.key) {
            binding = key_tables.invoke(selected_table, *decoded.key, invocation);
            if (binding && !*binding && was_prefix) {
                binding = key_tables.invoke(root_table, *decoded.key, invocation);
            }
        }
        if (!binding) {
            if (binding.error().code == TmuxErrorCode::backpressure &&
                invocation.retry_key_on_backpressure) {
                prefix_pending_ = was_prefix;
                return key_table::KeyBindingEffect::client_selection_unchanged;
            }
            --remaining_routing_steps_;
            consume_key(decoded.byte_count);
            failed_action_consumed_ = true;
            return std::unexpected(binding.error());
        }
        if (*binding) {
            if (**binding == key_table::KeyBindingEffect::client_detached) {
                clear();
                return key_table::KeyBindingEffect::client_detached;
            }
            --remaining_routing_steps_;
            consume_key(decoded.byte_count);
            if (**binding == key_table::KeyBindingEffect::client_selection_changed ||
                **binding == key_table::KeyBindingEffect::pane_program_input_changed ||
                **binding == key_table::KeyBindingEffect::pane_mode_changed ||
                **binding == key_table::KeyBindingEffect::window_layout_changed ||
                **binding == key_table::KeyBindingEffect::client_prompt_changed ||
                **binding == key_table::KeyBindingEffect::client_commands_admitted) {
                return **binding;
            }
            continue;
        }
        if (was_prefix || pane_table != root_table) {
            --remaining_routing_steps_;
            consume_key(decoded.byte_count);
            continue;
        }
        std::size_t passthrough_bytes = decoded.byte_count;
        const auto first = static_cast<unsigned char>(pending_bytes_.front());
        const bool plain_ascii = decoded.byte_count == 1 && first < 0x80U && first != 0x1bU;
        if (plain_ascii) {
            while (passthrough_bytes < byte_limit) {
                const auto byte = static_cast<unsigned char>(pending_bytes_[passthrough_bytes]);
                const auto candidate = key_table::KeyCode{byte};
                if (byte >= 0x80U || byte == 0x1bU || prefix_keys.contains(candidate) ||
                    key_tables.contains(root_table, candidate)) {
                    break;
                }
                ++passthrough_bytes;
            }
        }
        if (!program_input_capacity) {
            --remaining_routing_steps_;
            consume_key(passthrough_bytes);
            continue;
        }
        const auto admitted_bytes =
            plain_ascii ? std::min(passthrough_bytes, *program_input_capacity) : passthrough_bytes;
        if (admitted_bytes == 0 || admitted_bytes > *program_input_capacity) {
            return key_table::KeyBindingEffect::client_selection_unchanged;
        }
        auto admitted = SendPaneInput::execute(
            server, {selection.pane, pending_bytes_.substr(0, admitted_bytes)});
        if (!admitted) {
            return std::unexpected(admitted.error());
        }
        --remaining_routing_steps_;
        consume_key(admitted_bytes);
        return key_table::KeyBindingEffect::pane_program_input_changed;
    }
    return key_table::KeyBindingEffect::client_selection_unchanged;
}
} // namespace tmux_cxx
