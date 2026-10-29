#include "client/client_key_input.hpp"
#include "client/client.hpp"
#include "client/client_activity.hpp"
#include "server/state.hpp"
#include "session/session_activity.hpp"

#include <tmux_cxx/pane/operations/send_pane_input.hpp>

#include <algorithm>

namespace tmux_cxx {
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
    remaining_routing_steps_ = maximum_routing_steps;
    first_key_in_turn_ = true;
}

bool ClientKeyInput::routing_deferred(bool prompt_active) const {
    if (commands_pending() && !prompt_active)
        return false;
    return !pending_bytes_.empty() && (remaining_routing_steps_ == 0 || command_progress_deferred_);
}

bool ClientKeyInput::failed_action_consumed() const { return failed_action_consumed_; }

std::optional<TerminalKeyDecoder::Clock::time_point>
ClientKeyInput::next_key_deadline(bool prompt_active) const {
    if (commands_pending() && !prompt_active)
        return std::nullopt;
    return decoder_.next_deadline();
}

Result<key_table::KeyBindingEffect> ClientKeyInput::route_pending(
    Server &server, ClientId client, ClientSelection selection,
    const SessionPrefixKeys &prefix_keys, std::optional<std::size_t> program_input_capacity,
    const key_table::KeyTableCatalog &key_tables, std::string_view pane_table,
    TerminalKeyDecoder::Clock::time_point now, const commands::CommandCatalog *command_catalog) {
    failed_action_consumed_ = false;
    const auto entry = server.state_->clients.find(client);
    auto *status = entry == server.state_->clients.end() ? nullptr : &entry->second->status;
    if (commands_pending() && (!status || !status->has_prompt())) {
        command_progress_deferred_ = true;
        return key_table::KeyBindingEffect::client_selection_unchanged;
    }
    command_progress_deferred_ = false;
    if (!commands_pending())
        command_completion_.reset();
    /** @brief Consume accepted keys once while updating their original session's activity. */
    const auto consume = [&](std::size_t count) {
        SessionActivity::record(server, selection.session);
        ClientActivity::record(server, client);
        pending_bytes_.erase(0, count);
        decoder_.consume();
    };
    while (!pending_bytes_.empty()) {
        if (remaining_routing_steps_ == 0) {
            return key_table::KeyBindingEffect::client_selection_unchanged;
        }
        const auto decoded = decoder_.peek(pending_bytes_, now);
        if (decoded.status == TerminalKeyStatus::pending) {
            return key_table::KeyBindingEffect::client_selection_unchanged;
        }
        if (status && first_key_in_turn_)
            status->clear_message();
        first_key_in_turn_ = false;
        if (status && status->has_prompt()) {
            const auto edited =
                decoded.key ? status->handle_prompt_key(*decoded.key, server.state_->prompt_history)
                            : Result<PromptKeyResult>{PromptKeyResult::unchanged};
            --remaining_routing_steps_;
            consume(decoded.byte_count);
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
            consume(decoded.byte_count);
            prefix_pending_ = true;
            continue;
        }
        const bool was_prefix = prefix_pending_;
        const auto selected_table = was_prefix ? prefix_table : pane_table;
        prefix_pending_ = false;
        key_table::KeyBindingInvocation invocation{server, client, selection, prefix_keys.prefix};
        invocation.command_catalog = command_catalog;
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
            consume(decoded.byte_count);
            failed_action_consumed_ = true;
            return std::unexpected(binding.error());
        }
        if (*binding) {
            --remaining_routing_steps_;
            consume(decoded.byte_count);
            if (**binding == key_table::KeyBindingEffect::client_detached) {
                pending_bytes_.clear();
                return key_table::KeyBindingEffect::client_detached;
            }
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
            consume(decoded.byte_count);
            continue;
        }
        std::size_t passthrough_bytes = decoded.byte_count;
        const auto first = static_cast<unsigned char>(pending_bytes_.front());
        const bool plain_ascii = decoded.byte_count == 1 && first < 0x80U && first != 0x1bU;
        if (plain_ascii) {
            while (passthrough_bytes < pending_bytes_.size()) {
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
            consume(passthrough_bytes);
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
        consume(admitted_bytes);
        return key_table::KeyBindingEffect::pane_program_input_changed;
    }
    return key_table::KeyBindingEffect::client_selection_unchanged;
}
} // namespace tmux_cxx
