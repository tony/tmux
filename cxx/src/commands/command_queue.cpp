#include "commands/command_queue.hpp"

namespace tmux_cxx::commands {
Result<void> CommandQueue::enqueue(const CommandList &list, CommandContext context,
                                   CommandSource source) {
    if (list.size() == 0)
        return {};
    if (list.size() > command_queue_item_limit - item_count_ ||
        list.argument_bytes() > command_queue_byte_limit - argument_bytes_)
        return std::unexpected(
            TmuxError{TmuxErrorCode::backpressure, "client command queue is full"});
    const auto items = list.size();
    const auto bytes = list.argument_bytes();
    std::deque<PreparedCommand> commands;
    for (const auto &definition : list.definitions_->commands)
        commands.push_back(definition.prepare());
    groups_.push_back(
        {std::move(commands), std::nullopt, source, bytes, list.group_id(), std::move(context)});
    item_count_ += items;
    argument_bytes_ += bytes;
    return {};
}

Result<void> CommandQueue::enqueue_error(TmuxError error, CommandSource source) {
    std::size_t bytes = 0;
    for (const auto &text : {std::string_view(error.message), std::string_view(error.operation),
                             std::string_view(error.server_instance)}) {
        if (text.size() >= command_queue_byte_limit - bytes)
            return std::unexpected(TmuxError{TmuxErrorCode::backpressure,
                                             "queued command error exceeds storage bound"});
        bytes += text.size() + 1;
    }
    if (item_count_ == command_queue_item_limit ||
        bytes > command_queue_byte_limit - argument_bytes_)
        return std::unexpected(
            TmuxError{TmuxErrorCode::backpressure, "client command queue is full"});
    groups_.push_back({{}, std::move(error), source, bytes, {}, {}});
    ++item_count_;
    argument_bytes_ += bytes;
    return {};
}

void CommandQueue::discard_head_group() {
    const auto &group = groups_.front();
    item_count_ -= group.error ? 1 : group.commands.size();
    argument_bytes_ -= group.remaining_bytes;
    groups_.pop_front();
}

void CommandQueue::discard_failed_group() {
    const auto failed = groups_.front().id;
    for (auto group = groups_.begin(); group != groups_.end();) {
        if (group->id != failed) {
            ++group;
            continue;
        }
        item_count_ -= group->commands.size();
        argument_bytes_ -= group->remaining_bytes;
        group = groups_.erase(group);
    }
}

bool CommandQueue::finish_command() {
    auto &group = groups_.front();
    const auto bytes = group.commands.front().argument_bytes();
    group.commands.pop_front();
    group.remaining_bytes -= bytes;
    argument_bytes_ -= bytes;
    --item_count_;
    if (!group.commands.empty())
        return false;
    groups_.pop_front();
    return true;
}

std::optional<CommandQueueEvent> CommandQueue::advance_one(Server &server) {
    if (groups_.empty())
        return std::nullopt;
    auto &group = groups_.front();
    CommandInvocation invocation{server, group.context};
    const auto source = group.source;
    if (group.error) {
        auto error = std::move(*group.error);
        discard_head_group();
        return CommandQueueEvent{source, CommandQueueEventKind::fired,
                                 std::unexpected(std::move(error)), true};
    }
    auto &command = group.commands.front();
    if (pending_) {
        auto resumed = pending_->resume(invocation);
        if (resumed && !*resumed)
            return std::nullopt;
        pending_.reset();
        if (!resumed) {
            resumed.error().operation = command.name();
            auto error = std::move(resumed.error());
            discard_failed_group();
            return CommandQueueEvent{source, CommandQueueEventKind::resumed,
                                     std::unexpected(std::move(error)), true};
        }
        auto outcome = std::move(**resumed);
        const auto finished = finish_command();
        return CommandQueueEvent{source, CommandQueueEventKind::resumed, std::move(outcome),
                                 finished};
    }
    auto reply = command.execute(invocation);
    if (!reply) {
        auto error = std::move(reply.error());
        discard_failed_group();
        return CommandQueueEvent{source, CommandQueueEventKind::fired,
                                 std::unexpected(std::move(error)), true};
    }
    if (auto *outcome = std::get_if<CommandOutcome>(&*reply)) {
        auto completed = std::move(*outcome);
        const auto finished = finish_command();
        return CommandQueueEvent{source, CommandQueueEventKind::fired, std::move(completed),
                                 finished};
    }
    auto pending = std::move(std::get<PendingCommand>(*reply));
    if (!pending.resume) {
        const TmuxError error{TmuxErrorCode::invalid_argument,
                              "pending command requires a continuation",
                              std::string(command.name())};
        discard_failed_group();
        return CommandQueueEvent{source, CommandQueueEventKind::fired, std::unexpected(error),
                                 true};
    }
    pending_.emplace(std::move(pending));
    return CommandQueueEvent{source, CommandQueueEventKind::fired,
                             CommandOutcome{"", ClientContinuation::unchanged}, false};
}

void CommandQueue::clear() noexcept {
    pending_.reset();
    groups_.clear();
    item_count_ = 0;
    argument_bytes_ = 0;
}
} // namespace tmux_cxx::commands
