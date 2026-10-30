/*
 * Copyright (c) 2013 Nicholas Marriott <nicholas.marriott@gmail.com>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF MIND, USE, DATA OR PROFITS, WHETHER
 * IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING
 * OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

#include "commands/command_queue.hpp"
#include "hook/hook_diagnostics.hpp"

#include <iterator>

namespace tmux_cxx::commands {
namespace {
/** @brief Bound all strings retained by one ordered error or deferred file diagnostic. */
Result<std::size_t> error_bytes(const TmuxError &error) {
    std::size_t bytes = 0;
    for (const auto text : {std::string_view(error.message), std::string_view(error.operation),
                            std::string_view(error.server_instance)}) {
        if (text.size() >= command_queue_byte_limit - bytes)
            return std::unexpected(TmuxError{TmuxErrorCode::backpressure,
                                             "queued command error exceeds storage bound"});
        bytes += text.size() + 1;
    }
    return bytes;
}
} // namespace
Result<CommandCompletion> CommandInvocation::completion() const {
    if (!queue_ || !queue_->turn_)
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "completion requires an active queue invocation"});
    auto &completion = queue_->turn_->head->admission->completion_root->completion;
    if (!completion)
        completion = std::make_shared<CommandCompletionState>(CommandCompletionState::pending);
    return CommandCompletion{completion};
}

Result<void> CommandInvocation::insert(const CommandList &list, CommandContext child_context) {
    return insert(std::span{&list, 1}, std::move(child_context));
}

Result<void> CommandInvocation::insert(std::span<const CommandList> lists,
                                       CommandContext child_context) {
    if (!queue_ || !queue_->turn_)
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "command insertion requires an active queue invocation"});
    return queue_->insert(lists, std::move(child_context));
}

Result<void> CommandInvocation::insert_source_file_diagnostics(
    std::vector<configuration::SourceFileDiagnostic> diagnostics) {
    if (!queue_ || !queue_->turn_)
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "source diagnostics require an active queue invocation"});
    return queue_->insert_source_file_diagnostics(std::move(diagnostics));
}

CommandQueue::Turn::Turn(CommandQueue &queue, std::list<Item>::iterator head) noexcept
    : queue(queue), head(head) {
    queue.turn_ = this;
}

CommandQueue::Turn::~Turn() { queue.turn_ = nullptr; }

bool CommandQueue::has_capacity(std::size_t items, std::size_t bytes) const noexcept {
    const auto staged_items = turn_ ? turn_->staged.items.size() : 0;
    const auto staged_bytes = turn_ ? turn_->staged.retained_bytes : 0;
    return items <= command_queue_item_limit - item_count_ - staged_items &&
           bytes <= command_queue_byte_limit - retained_bytes_ - staged_bytes;
}

Result<CommandQueue::Batch> CommandQueue::prepare(std::span<const CommandList> lists,
                                                  CommandContext context, CommandSource source) {
    std::size_t count = 0;
    std::size_t bytes = 0;
    for (const auto &list : lists) {
        if (list.size() > command_queue_item_limit - count ||
            list.retained_bytes() > command_queue_byte_limit - bytes)
            return std::unexpected(
                TmuxError{TmuxErrorCode::backpressure, "client command queue is full"});
        count += list.size();
        bytes += list.retained_bytes();
    }
    Batch batch;
    if (count == 0)
        return batch;
    const auto hook_bytes =
        context.hook && (!turn_ || context.hook != turn_->head->admission->context.hook)
            ? context.hook->text_bytes()
            : 0;
    if (hook_bytes > command_queue_byte_limit - bytes || !has_capacity(count, bytes + hook_bytes))
        return std::unexpected(
            TmuxError{TmuxErrorCode::backpressure, "client command queue is full"});
    const auto owner = batch.admissions.insert(batch.admissions.end(),
                                               {std::move(context), source, count, {}, count});
    owner->completion_root = owner;
    owner->hook_bytes = hook_bytes;
    for (const auto &list : lists)
        for (const auto &entry : list.entries())
            batch.items.push_back({owner, entry.group, entry.definition.prepare(),
                                   entry.definition.retained_bytes(), std::nullopt,
                                   entry.location});
    batch.retained_bytes = bytes + hook_bytes;
    return batch;
}

Result<void> CommandQueue::enqueue(const CommandList &list, CommandContext context,
                                   CommandSource source) {
    return enqueue(std::span{&list, 1}, std::move(context), source);
}

Result<void> CommandQueue::enqueue(std::span<const CommandList> lists, CommandContext context,
                                   CommandSource source) {
    return admit(lists, std::move(context), source);
}

Result<CommandCompletion> CommandQueue::enqueue_observed(const CommandList &list,
                                                         CommandContext context,
                                                         CommandSource source) {
    return enqueue_observed(std::span{&list, 1}, std::move(context), source);
}

Result<CommandCompletion> CommandQueue::enqueue_observed(std::span<const CommandList> lists,
                                                         CommandContext context,
                                                         CommandSource source) {
    auto completion = std::make_shared<CommandCompletionState>(CommandCompletionState::pending);
    const auto admitted = admit(lists, std::move(context), source, completion);
    if (!admitted)
        return std::unexpected(admitted.error());
    return CommandCompletion{std::move(completion)};
}

Result<void> CommandQueue::admit(std::span<const CommandList> lists, CommandContext context,
                                 CommandSource source,
                                 std::shared_ptr<CommandCompletionState> completion) {
    auto batch = prepare(lists, std::move(context), source);
    if (!batch)
        return std::unexpected(batch.error());
    if (batch->items.empty()) {
        if (completion)
            *completion = CommandCompletionState::finished;
        return {};
    }
    batch->admissions.front().completion = std::move(completion);
    item_count_ += batch->items.size();
    retained_bytes_ += batch->retained_bytes;
    admissions_.splice(admissions_.end(), batch->admissions);
    items_.splice(items_.end(), batch->items);
    return {};
}

Result<void> CommandQueue::enqueue_error(TmuxError error, CommandSource source) {
    const auto bytes = error_bytes(error);
    if (!bytes)
        return std::unexpected(bytes.error());
    if (!has_capacity(1, *bytes))
        return std::unexpected(
            TmuxError{TmuxErrorCode::backpressure, "client command queue is full"});
    Batch batch;
    const auto owner = batch.admissions.insert(batch.admissions.end(), {{}, source, 1, {}, 1});
    owner->completion_root = owner;
    batch.items.push_back({owner, {}, std::move(error), *bytes, std::nullopt});
    batch.retained_bytes = *bytes;
    admissions_.splice(admissions_.end(), batch.admissions);
    items_.splice(items_.end(), batch.items);
    ++item_count_;
    retained_bytes_ += batch.retained_bytes;
    return {};
}

Result<CommandCompletion> CommandQueue::enqueue_callback(CommandCallback callback,
                                                         std::size_t retained_bytes,
                                                         CommandContext context,
                                                         CommandSource source) {
    if (!callback)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "queue callback requires an invocation"});
    const auto hook_bytes = context.hook ? context.hook->text_bytes() : 0;
    if (retained_bytes > command_queue_byte_limit ||
        hook_bytes > command_queue_byte_limit - retained_bytes ||
        !has_capacity(1, retained_bytes + hook_bytes))
        return std::unexpected(
            TmuxError{TmuxErrorCode::backpressure, "client command queue is full"});
    Batch batch;
    auto completion = std::make_shared<CommandCompletionState>(CommandCompletionState::pending);
    const auto owner = batch.admissions.insert(
        batch.admissions.end(), {std::move(context), source, 1, {}, 1, completion, hook_bytes});
    owner->completion_root = owner;
    batch.items.push_back({owner, {}, std::move(callback), retained_bytes, std::nullopt});
    admissions_.splice(admissions_.end(), batch.admissions);
    items_.splice(items_.end(), batch.items);
    ++item_count_;
    retained_bytes_ += retained_bytes + hook_bytes;
    return CommandCompletion{std::move(completion)};
}

Result<void> CommandQueue::enqueue(HookEvent event) {
    const auto bytes = event.facts.text_bytes();
    if (!has_capacity(1, bytes))
        return std::unexpected(TmuxError{TmuxErrorCode::backpressure,
                                         "server command queue cannot retain another hook event"});
    auto captured = std::make_shared<const HookEvent>(std::move(event));
    CommandContext context;
    context.hook = {captured, &captured->facts};
    Batch batch;
    const auto owner = batch.admissions.insert(batch.admissions.end(),
                                               {std::move(context), CommandSource::hook, 1, {}, 1});
    owner->completion_root = owner;
    owner->hook_bytes = bytes;
    batch.items.push_back({owner, {}, std::move(captured), 0, std::nullopt});
    admissions_.splice(admissions_.end(), batch.admissions);
    items_.splice(items_.end(), batch.items);
    ++item_count_;
    retained_bytes_ += bytes;
    return {};
}

Result<void> CommandQueue::insert_source_file_diagnostics(
    std::vector<configuration::SourceFileDiagnostic> diagnostics) {
    if (diagnostics.empty())
        return {};
    if (!has_capacity(diagnostics.size(), 0))
        return std::unexpected(
            TmuxError{TmuxErrorCode::backpressure, "client command queue is full"});
    std::vector<std::size_t> sizes;
    sizes.reserve(diagnostics.size());
    std::size_t bytes = 0;
    for (const auto &diagnostic : diagnostics) {
        const auto size = error_bytes(diagnostic.error);
        if (!size)
            return std::unexpected(size.error());
        if (*size > command_queue_byte_limit - bytes)
            return std::unexpected(TmuxError{TmuxErrorCode::backpressure,
                                             "source-file diagnostics exceed queue capacity"});
        sizes.push_back(*size);
        bytes += *size;
    }
    if (!has_capacity(diagnostics.size(), bytes))
        return std::unexpected(
            TmuxError{TmuxErrorCode::backpressure, "client command queue is full"});
    const auto parent = turn_->head->admission;
    Batch batch;
    CommandContext context;
    context.hook = parent->context.hook;
    const auto owner = batch.admissions.insert(
        batch.admissions.end(),
        {std::move(context), parent->source, diagnostics.size(), parent->completion_root, 0});
    for (std::size_t index = 0; index != diagnostics.size(); ++index)
        batch.items.push_back(
            {owner, {}, std::move(diagnostics[index]), sizes[index], std::nullopt});
    turn_->staged.retained_bytes += bytes;
    turn_->staged.admissions.splice(turn_->staged.admissions.end(), batch.admissions);
    turn_->staged.items.splice(turn_->staged.items.end(), batch.items);
    return {};
}

Result<void> CommandQueue::insert(std::span<const CommandList> lists, CommandContext context) {
    const auto owner = turn_->head->admission;
    auto batch = prepare(lists, std::move(context), owner->source);
    if (!batch)
        return std::unexpected(batch.error());
    if (batch->items.empty())
        return {};
    batch->admissions.front().completion_root = owner->completion_root;
    batch->admissions.front().outstanding_items = 0;
    turn_->staged.retained_bytes += batch->retained_bytes;
    turn_->staged.admissions.splice(turn_->staged.admissions.end(), batch->admissions);
    turn_->staged.items.splice(turn_->staged.items.end(), batch->items);
    return {};
}

void CommandQueue::publish(Turn &turn) noexcept {
    if (turn.staged.items.empty())
        return;
    const auto count = turn.staged.items.size();
    const auto tail = std::prev(turn.staged.items.end());
    const auto after = turn.head->insertion_tail.value_or(turn.head);
    for (auto &admission : turn.staged.admissions) {
        admission.completion_root->hook_bytes += admission.hook_bytes;
        admission.hook_bytes = 0;
    }
    turn.head->admission->completion_root->outstanding_items += count;
    item_count_ += count;
    retained_bytes_ += turn.staged.retained_bytes;
    admissions_.splice(admissions_.end(), turn.staged.admissions);
    items_.splice(std::next(after), turn.staged.items);
    turn.head->insertion_tail = tail;
    turn.staged.retained_bytes = 0;
}

bool CommandQueue::retire(std::list<Item>::iterator item) noexcept {
    const auto owner = item->admission;
    const auto root = owner->completion_root;
    retained_bytes_ -= item->retained_bytes;
    --item_count_;
    items_.erase(item);
    --owner->remaining_items;
    const auto finished = --root->outstanding_items == 0;
    if (owner != root && owner->remaining_items == 0)
        admissions_.erase(owner);
    if (finished) {
        retained_bytes_ -= root->hook_bytes;
        if (root->completion)
            *root->completion = CommandCompletionState::finished;
        admissions_.erase(root);
    }
    return finished;
}

bool CommandQueue::discard_failed_group() noexcept {
    const auto failed = items_.front().group;
    if (failed.value == 0)
        return retire(items_.begin());
    const auto root = items_.front().admission->completion_root;
    bool finished = false;
    for (auto item = items_.begin(); item != items_.end();) {
        if (item->group != failed) {
            ++item;
            continue;
        }
        const auto completes_root = !finished && item->admission->completion_root == root;
        const auto retired = retire(item++);
        if (completes_root)
            finished = retired;
    }
    return finished;
}

std::optional<CommandQueueEvent> CommandQueue::advance_one(Server &server,
                                                           const CommandCatalog *catalog) {
    auto event = advance_head(server, catalog);
    if (event && event->hook && !event->outcome)
        HookDiagnostics::record(server, *event->hook, event->outcome.error());
    return event;
}

void CommandQueue::insert_after_hook(const PreparedCommand &command,
                                     CommandInvocation &invocation) {
    const auto description = command.after_hook();
    if (!description || invocation.context.hook || !invocation.after_hook_targets)
        return;
    auto hook = std::make_shared<const HookInvocation>(HookInvocation{
        *description, CommandHookSubject{std::string(command.name()), command.parsed_arguments()},
        invocation.after_hook_targets->lookup});
    auto &staged = turn_->staged.items;
    const auto previous_tail = staged.empty() ? staged.end() : std::prev(staged.end());
    if (auto inserted =
            insert_hook_commands(invocation, hook, invocation.after_hook_targets->lookup,
                                 invocation.after_hook_targets->current);
        !inserted) {
        inserted.error().operation = description->name;
        HookDiagnostics::record(invocation.server, *hook, std::move(inserted.error()));
    }
    // Stock after-hooks precede bodies inserted during the command, including explicit firing.
    if (previous_tail != staged.end())
        staged.splice(staged.begin(), staged, std::next(previous_tail), staged.end());
}

std::optional<CommandQueueEvent> CommandQueue::advance_head(Server &server,
                                                            const CommandCatalog *catalog) {
    if (items_.empty() || turn_)
        return std::nullopt;
    Turn turn(*this, items_.begin());
    auto &item = *turn.head;
    const auto source = item.admission->source;
    const auto location = item.location;
    const auto hook = item.admission->context.hook;
    if (auto *diagnostic = std::get_if<configuration::SourceFileDiagnostic>(&item.work)) {
        const auto kind = diagnostic->origin == configuration::SourceFileDiagnosticOrigin::read
                              ? CommandQueueEventKind::source_file_read_error
                              : CommandQueueEventKind::source_file_configuration_error;
        auto error = std::move(diagnostic->error);
        const auto finished = retire(turn.head);
        return CommandQueueEvent{source,   kind,     std::unexpected(std::move(error)),
                                 finished, location, hook};
    }
    if (auto *diagnostic = std::get_if<TmuxError>(&item.work)) {
        auto error = std::move(*diagnostic);
        const auto finished = retire(turn.head);
        return CommandQueueEvent{source,
                                 CommandQueueEventKind::fired,
                                 std::unexpected(std::move(error)),
                                 finished,
                                 location,
                                 hook};
    }
    CommandInvocation invocation{server, item.admission->context, catalog};
    invocation.queue_ = this;
    bool retired = false;
    try {
        if (const auto *event = std::get_if<std::shared_ptr<const HookEvent>>(&item.work)) {
            auto delivered = (*event)->deliver(invocation);
            Result<CommandOutcome> outcome = CommandOutcome{"", ClientContinuation::unchanged};
            if (!delivered) {
                delivered.error().operation = hook->description.name;
                outcome = std::unexpected(std::move(delivered.error()));
            }
            publish(turn);
            const auto finished = retire(turn.head);
            retired = true;
            return CommandQueueEvent{
                source, CommandQueueEventKind::hook_event, std::move(outcome), finished, location,
                hook};
        }
        auto *command = std::get_if<PreparedCommand>(&item.work);
        const auto kind = !command       ? CommandQueueEventKind::callback
                          : item.pending ? CommandQueueEventKind::resumed
                                         : CommandQueueEventKind::fired;
        if (item.pending) {
            auto resumed = item.pending->resume(invocation);
            publish(turn);
            if (resumed && !*resumed)
                return std::nullopt;
            if (!resumed) {
                if (command)
                    resumed.error().operation = command->name();
                auto error = std::move(resumed.error());
                const auto finished = discard_failed_group();
                retired = true;
                return CommandQueueEvent{source,   kind,     std::unexpected(std::move(error)),
                                         finished, location, hook};
            }
            auto outcome = std::move(**resumed);
            const auto finished = retire(turn.head);
            retired = true;
            return CommandQueueEvent{source, kind, std::move(outcome), finished, location, hook};
        }
        auto reply = command ? command->execute(invocation)
                             : std::get<CommandCallback>(item.work)(invocation);
        if (command && reply &&
            (std::holds_alternative<CommandOutcome>(*reply) ||
             std::get<PendingCommand>(*reply).resume))
            insert_after_hook(*command, invocation);
        publish(turn);
        if (!reply) {
            auto error = std::move(reply.error());
            const auto finished = discard_failed_group();
            retired = true;
            return CommandQueueEvent{source,   kind,     std::unexpected(std::move(error)),
                                     finished, location, hook};
        }
        if (auto *outcome = std::get_if<CommandOutcome>(&*reply)) {
            auto completed = std::move(*outcome);
            const auto finished = retire(turn.head);
            retired = true;
            return CommandQueueEvent{source, kind, std::move(completed), finished, location, hook};
        }
        auto pending = std::move(std::get<PendingCommand>(*reply));
        if (!pending.resume) {
            TmuxError error{TmuxErrorCode::invalid_argument,
                            "pending command requires a continuation",
                            command ? std::string(command->name()) : std::string{}};
            const auto finished = discard_failed_group();
            retired = true;
            return CommandQueueEvent{source,   kind,     std::unexpected(std::move(error)),
                                     finished, location, hook};
        }
        item.pending.emplace(std::move(pending));
        return CommandQueueEvent{
            source, kind, CommandOutcome{"", ClientContinuation::unchanged}, false, location, hook};
    } catch (...) {
        publish(turn);
        if (!retired) {
            if (std::holds_alternative<std::shared_ptr<const HookEvent>>(item.work))
                retire(turn.head);
            else
                discard_failed_group();
        }
        throw;
    }
}

void CommandQueue::clear() noexcept {
    for (const auto &admission : admissions_)
        if (admission.completion)
            *admission.completion = CommandCompletionState::cancelled;
    items_.clear();
    admissions_.clear();
    item_count_ = 0;
    retained_bytes_ = 0;
}
} // namespace tmux_cxx::commands
