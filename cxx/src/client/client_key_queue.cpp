#include "client/client_key_input.hpp"

#include "client/client.hpp"
#include "client/client_command_queue.hpp"
#include "pane/pane.hpp"
#include "server/state.hpp"

#include <limits>

namespace tmux_cxx {
Result<void> ClientKeyInput::admit_keys(Server &server, ClientId client,
                                        TerminalKeyDecoder::Clock::time_point now) {
    discard_cancelled();
    auto queue = ClientCommandQueue::borrow(server, client);
    if (!queue)
        return std::unexpected(queue.error());
    if (!commands_pending()) {
        command_completion_.reset();
        command_progress_deferred_ = false;
    }
    blocked_key_charge_.reset();
    const auto batch = next_key_identity_;
    while (admitted_bytes_ < pending_bytes_.size() && remaining_admission_steps_ != 0) {
        const auto decoded =
            decoder_.peek(std::string_view(pending_bytes_).substr(admitted_bytes_), now);
        if (decoded.status == TerminalKeyStatus::pending)
            break;
        if (next_key_identity_ == std::numeric_limits<std::uint64_t>::max())
            return std::unexpected(
                TmuxError{TmuxErrorCode::backpressure, "client key identities exhausted"});
        const auto identity = next_key_identity_;
        commands::CommandCallback callback =
            /** @brief Execute at this FIFO position, retaining only client and key identities on
               wait. */
            [client,
             identity](commands::CommandInvocation &call) -> Result<commands::CommandReply> {
            auto outcome = advance_key(call, client, identity);
            if (!outcome)
                return std::unexpected(outcome.error());
            if (*outcome)
                return commands::CommandReply{std::move(**outcome)};
            return commands::PendingCommand{
                {}, /** @brief Retry against current client state after external progress. */
                [client, identity](commands::CommandInvocation &resumed) {
                    return advance_key(resumed, client, identity);
                }};
        };
        queued_keys_.push_back({identity, batch, decoded, {}});
        const auto charge =
            sizeof(QueuedKey) + decoded.byte_count + 2 * (sizeof(ClientId) + sizeof(std::uint64_t));
        // Prepare all client-owned storage before publishing the queue callback.
        Result<commands::CommandCompletion> completion =
            /** @brief Roll back prepared metadata if publishing its callback cannot allocate. */
            [&]() {
                try {
                    return queue->get().enqueue_callback(std::move(callback), charge, {client},
                                                         commands::CommandSource::submitted);
                } catch (...) {
                    queued_keys_.pop_back();
                    throw;
                }
            }();
        if (!completion) {
            queued_keys_.pop_back();
            if (completion.error().code != TmuxErrorCode::backpressure)
                return std::unexpected(completion.error());
            blocked_key_charge_ = charge;
            break;
        }
        queued_keys_.back().completion = std::move(*completion);
        admitted_bytes_ += decoded.byte_count;
        decoder_.consume();
        ++next_key_identity_;
        --remaining_admission_steps_;
    }
    return {};
}

bool ClientKeyInput::admission_ready(const commands::CommandQueue &queue) const {
    return pending_bytes_.size() > admitted_bytes_ && blocked_key_charge_ &&
           queue.has_capacity(1, *blocked_key_charge_);
}

Result<key_table::KeyBindingEffect>
ClientKeyInput::route_client(Server &server, ClientId client_id,
                             TerminalKeyDecoder::Clock::time_point now,
                             commands::CommandInvocation *ordered_command, std::size_t byte_limit) {
    const auto client = server.state_->clients.find(client_id);
    if (client == server.state_->clients.end() || !client->second->session)
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "client is no longer attached"});
    const auto session = server.state_->sessions.find(*client->second->session);
    if (session == server.state_->sessions.end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "session no longer exists"});
    const auto link = server.state_->window_links.find(session->second.current);
    if (link == server.state_->window_links.end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "window link no longer exists"});
    const auto window = server.state_->windows.find(link->second.window);
    if (window == server.state_->windows.end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "window no longer exists"});
    const auto pane = server.state_->panes.find(window->second.active);
    if (pane == server.state_->panes.end())
        return std::unexpected(TmuxError{TmuxErrorCode::not_found, "pane no longer exists"});
    const auto prefixes = server.session_prefix_keys(session->first);
    if (!prefixes)
        return std::unexpected(prefixes.error());
    std::string_view table = "root";
    if (pane->second->copy_mode) {
        const auto mode = server.window_mode_keys(window->first);
        if (!mode)
            return std::unexpected(mode.error());
        table = *mode == WindowModeKeys::vi ? "copy-mode-vi" : "copy-mode";
    }
    return route_pending(server, client_id,
                         {session->first, link->first, window->first, pane->first}, *prefixes,
                         pane->second->client_program_input_capacity(), server.state_->key_tables,
                         table, now, ordered_command, byte_limit);
}

Result<void> ClientKeyInput::edit_prompt(Server &server, ClientId client_id,
                                         TerminalKeyDecoder::Clock::time_point now) {
    discard_cancelled();
    const auto client = server.state_->clients.find(client_id);
    if (client == server.state_->clients.end() || !client->second->status.has_prompt())
        return {};
    const auto edited = route_client(server, client_id, now, nullptr, pending_bytes_.size());
    if (!edited)
        return std::unexpected(edited.error());
    return {};
}

Result<std::optional<commands::CommandOutcome>>
ClientKeyInput::advance_key(commands::CommandInvocation &invocation, ClientId client_id,
                            std::uint64_t identity) {
    const commands::CommandOutcome completed{"", commands::ClientContinuation::unchanged};
    const auto client = invocation.server.state_->clients.find(client_id);
    if (client == invocation.server.state_->clients.end() || !client->second->session ||
        client->second->detach_requested_from)
        return completed;
    auto &input = client->second->key_input;
    input.discard_cancelled();
    if (input.queued_keys_.empty() || identity < input.queued_keys_.front().identity)
        return completed;
    if (client->second->status.has_prompt())
        return std::nullopt;
    if (identity != input.queued_keys_.front().identity)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "client key is out of queue order"});
    const auto batch = input.queued_keys_.front().batch;
    std::size_t byte_limit = 0;
    for (const auto &key : input.queued_keys_) {
        if (key.batch != batch)
            break;
        byte_limit += key.decoded.byte_count;
    }
    input.remaining_routing_steps_ = maximum_routing_steps;
    const auto routed = input.route_client(
        invocation.server, client_id, TerminalKeyDecoder::Clock::now(), &invocation, byte_limit);
    if (!routed) {
        if (!input.failed_action_consumed() && !input.queued_keys_.empty())
            input.consume(input.queued_keys_.front().decoded.byte_count);
        return std::unexpected(routed.error());
    }
    if (!input.queued_keys_.empty() && input.queued_keys_.front().identity == identity)
        return std::nullopt;
    return completed;
}
} // namespace tmux_cxx
