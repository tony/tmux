#include "client/stock_client_lifecycle.hpp"
#include "commands/command_queue.hpp"
#include "server/api_catalogs.hpp"

#include <tmux_cxx/server/server.hpp>

#include <gtest/gtest.h>
#include <limits>
#include <memory>
#include <stdexcept>

namespace tmux_cxx {
namespace {
/** @brief Observe disposal of a move-owned callback resource after rejection, completion, or
 * cancellation. */
struct CallbackLease {
    /** @brief Borrow the test's destruction marker for this resource's lifetime. */
    explicit CallbackLease(bool &released) : released(released) {}
    /** @brief Record resource retirement without retaining queue or server ownership. */
    ~CallbackLease() { released = true; }
    bool &released; ///< Test marker outliving this lease and its callback.
};
} // namespace

/** @brief Resolve live state at the callback's FIFO position and finish its children before later
 * admissions. */
TEST(CommandCallback, ResolvesAtItsPositionAndRetainsInsertedCommands) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    const auto &catalog = catalogs->stock_commands;
    const auto earlier = commands::CommandList::from_control_text(
        catalog, "wait-for opening; set-buffer -b selection first");
    const auto later =
        commands::CommandList::from_control_text(catalog, "set-buffer -b selection later");
    ASSERT_TRUE(earlier && later);
    Server server;
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*earlier, {*client}, commands::CommandSource::startup));
    /** @brief Read the selection only when invoked and retain independently grouped child commands.
     */
    auto callback = [name = std::make_unique<std::string>("chosen")](
                        commands::CommandInvocation &invocation) -> Result<commands::CommandReply> {
        const auto selected = invocation.server.read_paste_buffer("selection");
        if (!selected)
            return std::unexpected(selected.error());
        const auto children = commands::CommandList::from_control_text(
            *invocation.command_catalog, "set-buffer -b " + *name + " " + *selected +
                                             "; wait-for child; set-buffer -b descendant done");
        if (!children)
            return std::unexpected(children.error());
        if (auto inserted = invocation.insert(*children, invocation.context); !inserted)
            return std::unexpected(inserted.error());
        return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
    };
    const auto root = queue.enqueue_callback(std::move(callback), 6, {*client},
                                             commands::CommandSource::submitted);
    ASSERT_TRUE(root);
    ASSERT_TRUE(queue.enqueue(*later, {}, commands::CommandSource::submitted));
    const auto waiting = queue.advance_one(server, &catalog);
    ASSERT_TRUE(waiting);
    ASSERT_TRUE(waiting->outcome) << waiting->outcome.error().message;
    EXPECT_TRUE(queue.waiting());
    EXPECT_FALSE(queue.advance_one(server, &catalog));
    EXPECT_FALSE(server.read_paste_buffer("chosen"));
    ASSERT_TRUE(server.signal_wait_channel("opening"));
    ASSERT_TRUE(queue.advance_one(server, &catalog));
    ASSERT_TRUE(queue.advance_one(server, &catalog));
    EXPECT_FALSE(queue.needs_command_guard());
    const auto selected = queue.advance_one(server, &catalog);
    ASSERT_TRUE(selected && selected->outcome);
    EXPECT_EQ(selected->kind, commands::CommandQueueEventKind::callback);
    EXPECT_FALSE(selected->list_finished);
    EXPECT_EQ(root->state(), commands::CommandCompletionState::pending);
    EXPECT_TRUE(queue.needs_command_guard());
    ASSERT_TRUE(queue.advance_one(server, &catalog));
    EXPECT_EQ(*server.read_paste_buffer("chosen"), "first");
    ASSERT_TRUE(queue.advance_one(server, &catalog));
    EXPECT_TRUE(queue.waiting());
    EXPECT_FALSE(server.read_paste_buffer("descendant"));
    EXPECT_EQ(*server.read_paste_buffer("selection"), "first");
    ASSERT_TRUE(server.signal_wait_channel("child"));
    ASSERT_TRUE(queue.advance_one(server, &catalog));
    const auto finished = queue.advance_one(server, &catalog);
    ASSERT_TRUE(finished && finished->outcome);
    EXPECT_TRUE(finished->list_finished);
    EXPECT_EQ(root->state(), commands::CommandCompletionState::finished);
    EXPECT_EQ(*server.read_paste_buffer("descendant"), "done");
    ASSERT_TRUE(queue.advance_one(server, &catalog));
    EXPECT_EQ(*server.read_paste_buffer("selection"), "later");
    EXPECT_TRUE(queue.empty());
}

/** @brief Resume callbacks without reinvocation and release pending resources on completion or
 * queue cancellation. */
TEST(CommandCallback, OwnsSuspensionAndCancellation) {
    for (const bool cancel : {false, true}) {
        SCOPED_TRACE(cancel);
        Server server;
        bool released = false;
        commands::CommandQueue queue;
        /** @brief Begin one real wait and transfer the resource to its move-owned continuation. */
        auto callback =
            [lease = std::make_unique<CallbackLease>(released)](
                commands::CommandInvocation &invocation) mutable -> Result<commands::CommandReply> {
            if (auto started = invocation.server.set_paste_buffer("started", "yes"); !started)
                return std::unexpected(started.error());
            auto wait = invocation.server.wait_for_signal("ready");
            if (!wait)
                return std::unexpected(wait.error());
            /** @brief Consume readiness once and record the effect only after the owned wait
             * completes. */
            auto resume = [lease = std::move(lease),
                           wait = std::move(*wait)](commands::CommandInvocation &current) mutable
                -> Result<std::optional<commands::CommandOutcome>> {
                auto ready = wait.poll();
                if (!ready)
                    return std::unexpected(ready.error());
                if (!*ready)
                    return std::optional<commands::CommandOutcome>{};
                if (auto done = current.server.set_paste_buffer("finished", "yes"); !done)
                    return std::unexpected(done.error());
                return std::optional{
                    commands::CommandOutcome{"", commands::ClientContinuation::unchanged}};
            };
            return commands::PendingCommand{std::nullopt, std::move(resume)};
        };
        auto root =
            queue.enqueue_callback(std::move(callback), 0, {}, commands::CommandSource::submitted);
        ASSERT_TRUE(root);
        EXPECT_FALSE(queue.needs_command_guard());
        const auto started = queue.advance_one(server);
        ASSERT_TRUE(started && started->outcome);
        EXPECT_EQ(started->kind, commands::CommandQueueEventKind::callback);
        EXPECT_TRUE(queue.waiting());
        EXPECT_FALSE(released);
        ASSERT_TRUE(server.set_paste_buffer("started", "preserved"));
        EXPECT_FALSE(queue.advance_one(server));
        EXPECT_EQ(*server.read_paste_buffer("started"), "preserved");
        if (cancel) {
            queue.clear();
            EXPECT_EQ(root->state(), commands::CommandCompletionState::cancelled);
            EXPECT_FALSE(server.read_paste_buffer("finished"));
        } else {
            ASSERT_TRUE(server.signal_wait_channel("ready"));
            const auto finished = queue.advance_one(server);
            ASSERT_TRUE(finished && finished->outcome);
            EXPECT_EQ(finished->kind, commands::CommandQueueEventKind::callback);
            EXPECT_TRUE(finished->list_finished);
            EXPECT_EQ(root->state(), commands::CommandCompletionState::finished);
            EXPECT_EQ(*server.read_paste_buffer("finished"), "yes");
        }
        EXPECT_TRUE(released);
        EXPECT_TRUE(queue.empty());
    }
}

/** @brief Callback failures preserve accepted children and unrelated callbacks, including during
 * exception unwinding. */
TEST(CommandCallback, FailureDoesNotPruneOtherUngroupedWork) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    const auto child = commands::CommandList::from_control_text(catalogs->stock_commands,
                                                                "set-buffer -b child retained");
    ASSERT_TRUE(child);
    for (const bool throws : {false, true}) {
        SCOPED_TRACE(throws);
        Server server;
        commands::CommandQueue queue;
        /** @brief Accept one child before an error that cannot discard another callback's
         * admission. */
        auto callback =
            [child = *child,
             throws](commands::CommandInvocation &invocation) -> Result<commands::CommandReply> {
            if (auto inserted = invocation.insert(child, invocation.context); !inserted)
                return std::unexpected(inserted.error());
            if (throws)
                throw std::runtime_error("callback failure");
            return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument, "callback failure"});
        };
        const auto root = queue.enqueue_callback(std::move(callback), child->retained_bytes(), {},
                                                 commands::CommandSource::submitted);
        const auto tail = queue.enqueue_callback(
            /** @brief Make later callback execution visible through the shared buffer store. */
            [](commands::CommandInvocation &invocation) -> Result<commands::CommandReply> {
                if (auto stored = invocation.server.set_paste_buffer("tail", "retained"); !stored)
                    return std::unexpected(stored.error());
                return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
            },
            0, {}, commands::CommandSource::submitted);
        ASSERT_TRUE(root && tail);
        if (throws) {
            EXPECT_THROW(queue.advance_one(server), std::runtime_error);
        } else {
            const auto failed = queue.advance_one(server);
            ASSERT_TRUE(failed);
            EXPECT_FALSE(failed->outcome);
            EXPECT_FALSE(failed->list_finished);
        }
        EXPECT_EQ(root->state(), commands::CommandCompletionState::pending);
        ASSERT_TRUE(queue.advance_one(server));
        EXPECT_EQ(*server.read_paste_buffer("child"), "retained");
        EXPECT_EQ(root->state(), commands::CommandCompletionState::finished);
        EXPECT_EQ(tail->state(), commands::CommandCompletionState::pending);
        ASSERT_TRUE(queue.advance_one(server));
        EXPECT_EQ(*server.read_paste_buffer("tail"), "retained");
        EXPECT_EQ(tail->state(), commands::CommandCompletionState::finished);
        EXPECT_TRUE(queue.empty());
    }
}

/** @brief Reject empty callbacks and capacity overflow atomically, then reclaim every reservation
 * on cancellation. */
TEST(CommandCallback, AdmissionBoundsIncludeRetainedPayloads) {
    Server server;
    commands::CommandQueue queue;
    auto empty = queue.enqueue_callback({}, 0, {}, commands::CommandSource::submitted);
    ASSERT_FALSE(empty);
    EXPECT_EQ(empty.error().code, TmuxErrorCode::invalid_argument);
    for (const auto bytes :
         {commands::command_queue_byte_limit + 1, std::numeric_limits<std::size_t>::max()}) {
        bool released = false;
        auto rejected = queue.enqueue_callback(
            /** @brief Retain a resource whose rejection must release it without invoking the body.
             */
            [lease = std::make_unique<CallbackLease>(released)](
                commands::CommandInvocation &) -> Result<commands::CommandReply> {
                throw std::runtime_error("rejected callback executed");
            },
            bytes, {}, commands::CommandSource::submitted);
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, TmuxErrorCode::backpressure);
        EXPECT_TRUE(released);
        EXPECT_TRUE(queue.empty());
    }
    /** @brief Provide a harmless callback for reservation and item-capacity checks. */
    const auto completed = [](commands::CommandInvocation &) -> Result<commands::CommandReply> {
        return commands::CommandOutcome{"", commands::ClientContinuation::unchanged};
    };
    const auto full = queue.enqueue_callback(completed, commands::command_queue_byte_limit, {},
                                             commands::CommandSource::submitted);
    ASSERT_TRUE(full);
    const auto overflow =
        queue.enqueue_callback(completed, 1, {}, commands::CommandSource::submitted);
    ASSERT_FALSE(overflow);
    EXPECT_EQ(overflow.error().code, TmuxErrorCode::backpressure);
    queue.clear();
    EXPECT_EQ(full->state(), commands::CommandCompletionState::cancelled);
    for (std::size_t index = 0; index < commands::command_queue_item_limit; ++index)
        ASSERT_TRUE(queue.enqueue_callback(completed, 0, {}, commands::CommandSource::submitted));
    const auto exhausted =
        queue.enqueue_callback(completed, 0, {}, commands::CommandSource::submitted);
    ASSERT_FALSE(exhausted);
    EXPECT_EQ(exhausted.error().code, TmuxErrorCode::backpressure);
    queue.clear();
    const auto reclaimed = queue.enqueue_callback(completed, commands::command_queue_byte_limit, {},
                                                  commands::CommandSource::submitted);
    ASSERT_TRUE(reclaimed);
    ASSERT_TRUE(queue.advance_one(server));
    EXPECT_EQ(reclaimed->state(), commands::CommandCompletionState::finished);
    EXPECT_TRUE(queue.empty());
}
} // namespace tmux_cxx
