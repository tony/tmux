#include "commands/command_list.hpp"
#include "commands/command_queue.hpp"
#include "commands/command_registry.hpp"
#include "hook/server_hook_events.hpp"
#include "hook/server_hook_tables.hpp"
#include "server/api_catalogs.hpp"
#include "session/operations/rename_session_command.hpp"

#include <tmux_cxx/server/server.hpp>
#include <tmux_cxx/wait_channel/operations/wait_for_signal.hpp>

#include <gtest/gtest.h>

namespace tmux_cxx {
namespace {
/** @brief Exercise after-hook retention through a real native wait without adding stock syntax. */
struct AwaitAfterHook {
    using Request = bool; ///< Whether readiness reports an execution failure.
    static constexpr std::array operations{
        WaitForSignal::description.id}; ///< Real wait dependency.
    static constexpr commands::CommandDescription description{
        .name = "await-after-hook",
        .syntax = "await-after-hook [fail]",
        .aliases = {},
        .operations = operations,
        .after_hook = RenameSessionCommand::description.after_hook};
    ///< Fixture reuses a supported assignment while exercising a waiting invocation.
    /** @brief Select successful or failed resumption without retaining parser arguments. */
    static Result<Request> read(std::span<const std::string> arguments) {
        if (arguments.empty())
            return false;
        if (arguments.size() == 1 && arguments.front() == "fail")
            return true;
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "expected fail or no arguments"});
    }
    /** @brief Select the hook target once and suspend on an owned native signal registration. */
    static Result<commands::CommandReply> execute(commands::CommandInvocation &invocation,
                                                  bool fail) {
        auto wait = WaitForSignal::execute(invocation.server, {"after-hook-release", std::nullopt});
        if (!wait)
            return std::unexpected(wait.error());
        invocation.after_hook_target = invocation.context.current;
        return commands::PendingCommand{
            std::nullopt,
            /** @brief Resume the existing wait without repeating target or hook selection. */
            [wait = std::move(*wait), fail](commands::CommandInvocation &) mutable
                -> Result<std::optional<commands::CommandOutcome>> {
                const auto ready = wait.poll();
                if (!ready)
                    return std::unexpected(ready.error());
                if (!*ready)
                    return std::optional<commands::CommandOutcome>{};
                if (fail)
                    return std::unexpected(
                        TmuxError{TmuxErrorCode::not_found, "fixture resumption failed"});
                return std::optional{
                    commands::CommandOutcome{"", commands::ClientContinuation::unchanged}};
            }};
    }
};

/** @brief Retain the selected body and target independently of later assignment and name changes.
 */
TEST(CommandAfterHooks, SelectsOnInvocationAndCompletesAfterDescendants) {
    Server server;
    const auto session = server.create_session("before", "/bin/cat");
    const auto other = server.create_session("caller", "/bin/cat");
    ASSERT_TRUE(session && other);
    ASSERT_TRUE(server.set_hook(SessionHooks{session->id}, "after-rename-session",
                                "set-buffer -b selected original"));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto list = commands::CommandList::from_control_text(
        catalog, "rename -t before after; display-message -p '#{session_name}'");
    ASSERT_TRUE(list);
    commands::CommandContext context;
    context.current = commands::CommandTarget{other->id, other->link, other->window, other->pane};
    commands::CommandQueue queue;
    auto completion = queue.enqueue_observed(*list, context, commands::CommandSource::submitted);
    ASSERT_TRUE(completion);
    const auto initial = queue.advance_one(server, &catalog);
    ASSERT_TRUE(initial && initial->outcome);
    EXPECT_FALSE(initial->list_finished);
    EXPECT_FALSE(server.read_paste_buffer("selected"));
    ASSERT_TRUE(server.set_hook(SessionHooks{session->id}, "after-rename-session",
                                "set-buffer -b selected replacement"));
    const auto hook = queue.advance_one(server, &catalog);
    ASSERT_TRUE(hook && hook->outcome && hook->hook);
    EXPECT_EQ(hook->hook->description.name, "after-rename-session");
    ASSERT_TRUE(hook->hook->target);
    EXPECT_EQ(hook->hook->target->session, session->id);
    const auto &subject = std::get<CommandHookSubject>(hook->hook->subject);
    EXPECT_EQ(subject.name, "rename-session");
    EXPECT_EQ(subject.arguments, (std::vector<std::string>{"-t", "before", "after"}));
    const auto selected = server.read_paste_buffer("selected");
    ASSERT_TRUE(selected);
    EXPECT_EQ(*selected, "original");
    const auto tail = queue.advance_one(server, &catalog);
    ASSERT_TRUE(tail && tail->outcome);
    EXPECT_FALSE(tail->hook);
    EXPECT_EQ(tail->outcome->output, "caller\n");
    EXPECT_TRUE(tail->list_finished);
    EXPECT_TRUE(queue.empty());
    EXPECT_EQ(completion->state(), commands::CommandCompletionState::finished);
}

/** @brief Preserve initial hook selection across waiting, replacement, and failed resumption. */
TEST(CommandAfterHooks, WaitingCommandRetainsSelectedBody) {
    for (const bool fail : {false, true}) {
        Server server;
        const auto session = server.create_session("waiting", "/bin/cat");
        ASSERT_TRUE(session);
        ASSERT_TRUE(server.set_hook(SessionHooks{session->id}, "after-rename-session",
                                    "set-buffer -b retained original"));
        const auto &catalogs = ServerApiCatalogs::borrow(server);
        commands::CommandRegistry registry;
        ASSERT_TRUE(registry.add<AwaitAfterHook>());
        auto catalog = std::move(registry).freeze(catalogs.native_operations);
        ASSERT_TRUE(catalog);
        auto list = commands::CommandList::from_control_text(
            *catalog, fail ? "await-after-hook fail" : "await-after-hook");
        ASSERT_TRUE(list);
        commands::CommandContext context;
        context.current =
            commands::CommandTarget{session->id, session->link, session->window, session->pane};
        commands::CommandQueue queue;
        const auto completion =
            queue.enqueue_observed(*list, context, commands::CommandSource::submitted);
        ASSERT_TRUE(completion);
        const auto initial = queue.advance_one(server, &*catalog);
        ASSERT_TRUE(initial && initial->outcome);
        EXPECT_TRUE(queue.waiting());
        EXPECT_FALSE(queue.advance_one(server, &*catalog));
        ASSERT_TRUE(server.set_hook(SessionHooks{session->id}, "after-rename-session",
                                    "set-buffer -b retained replacement"));
        ASSERT_TRUE(server.signal_wait_channel("after-hook-release"));
        const auto resumed = queue.advance_one(server, &*catalog);
        ASSERT_TRUE(resumed);
        EXPECT_EQ(resumed->outcome.has_value(), !fail);
        EXPECT_FALSE(resumed->list_finished);
        const auto hook = queue.advance_one(server, &*catalog);
        ASSERT_TRUE(hook && hook->outcome && hook->hook);
        EXPECT_EQ(hook->hook->target->session, session->id);
        const auto value = server.read_paste_buffer("retained");
        ASSERT_TRUE(value);
        EXPECT_EQ(*value, "original");
        EXPECT_TRUE(queue.empty());
        EXPECT_EQ(completion->state(), commands::CommandCompletionState::finished);
    }
}

/** @brief Suppress recursive after-hooks while preserving separate member failures and caller
 * commands. */
TEST(CommandAfterHooks, MemberFailuresRemainIndependentOfPrimarySuccess) {
    Server server;
    const auto session = server.create_session("before", "/bin/cat");
    ASSERT_TRUE(session);
    const auto target = "$" + std::to_string(session->id.value);
    ASSERT_TRUE(server.set_hook(SessionHooks{session->id}, "after-rename-session",
                                "rename-session -t " + target +
                                    " inside; has-session -t missing; "
                                    "set-buffer -b skipped bad"));
    ASSERT_TRUE(server.set_hook_member(SessionHooks{session->id}, "after-rename-session", 7,
                                       "set-buffer -b sibling survived"));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto list = commands::CommandList::from_control_text(
        catalog, "rename-session -t before primary; set-buffer -b caller survived");
    ASSERT_TRUE(list);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*list, {}, commands::CommandSource::submitted));
    const auto initial = queue.advance_one(server, &catalog);
    ASSERT_TRUE(initial && initial->outcome);
    for (unsigned count = 0; count != 4; ++count)
        ASSERT_TRUE(queue.advance_one(server, &catalog));
    EXPECT_TRUE(queue.empty());
    EXPECT_EQ(server.sessions().front().name, "inside");
    EXPECT_FALSE(server.read_paste_buffer("skipped"));
    EXPECT_TRUE(server.read_paste_buffer("sibling"));
    EXPECT_TRUE(server.read_paste_buffer("caller"));
    const auto diagnostics = ServerHookEvents::diagnostics(server).records();
    ASSERT_EQ(diagnostics.size(), 1U);
    EXPECT_EQ(diagnostics.front().error.code, TmuxErrorCode::not_found);
    EXPECT_EQ(diagnostics.front().invocation.description.name, "after-rename-session");
}

/** @brief Reject a complete after-hook batch under pressure without reversing the successful
 * rename. */
TEST(CommandAfterHooks, AdmissionFailurePreservesPrimaryEffect) {
    Server server;
    const auto session = server.create_session("before", "/bin/cat");
    ASSERT_TRUE(session);
    ASSERT_TRUE(server.set_hook(SessionHooks{session->id}, "after-rename-session",
                                "set-buffer -b unadmitted bad"));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto rename =
        commands::CommandList::from_control_text(catalog, "rename-session -t before committed");
    const auto filler = commands::CommandList::from_control_text(catalog, "has-session -t before");
    ASSERT_TRUE(rename && filler);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*rename, {}, commands::CommandSource::submitted));
    for (std::size_t count = 1; count != commands::command_queue_item_limit; ++count)
        ASSERT_TRUE(queue.enqueue(*filler, {}, commands::CommandSource::submitted));
    const auto initial = queue.advance_one(server, &catalog);
    ASSERT_TRUE(initial && initial->outcome);
    EXPECT_EQ(server.sessions().front().name, "committed");
    EXPECT_FALSE(server.read_paste_buffer("unadmitted"));
    const auto diagnostics = ServerHookEvents::diagnostics(server).records();
    ASSERT_EQ(diagnostics.size(), 1U);
    EXPECT_EQ(diagnostics.front().error.code, TmuxErrorCode::backpressure);
    EXPECT_EQ(diagnostics.front().error.operation, "after-rename-session");
    EXPECT_EQ(diagnostics.front().invocation.description.name, "after-rename-session");
}

/** @brief Charge command facts after the trigger retires and release them on completion or
 * cancellation. */
TEST(CommandAfterHooks, CapturedArgumentsRemainChargedThroughWaitingBody) {
    for (const bool cancel : {false, true}) {
        SCOPED_TRACE(cancel ? "cancel" : "complete");
        Server server;
        const auto session = server.create_session("before", "/bin/cat");
        ASSERT_TRUE(session);
        const auto &catalogs = ServerApiCatalogs::borrow(server);
        commands::CommandRegistry registry;
        ASSERT_TRUE(registry.add<AwaitAfterHook>());
        auto catalog = std::move(registry).freeze(catalogs.native_operations);
        ASSERT_TRUE(catalog);
        const auto wait = commands::CommandList::from_control_text(*catalog, "await-after-hook");
        ASSERT_TRUE(wait);
        const auto &description = *RenameSessionCommand::description.after_hook;
        const auto table =
            ServerHookTables::for_owner(server, SessionHooks{session->id}, description);
        ASSERT_TRUE(table);
        ASSERT_TRUE((*table)->replace(description.name, *wait));
        const auto rename = commands::CommandList::from_control_text(
            catalogs.stock_commands, "rename-session -t before " + std::string(128, 'a'));
        ASSERT_TRUE(rename);
        commands::CommandQueue queue;
        const auto completion =
            queue.enqueue_observed(*rename, {}, commands::CommandSource::submitted);
        ASSERT_TRUE(completion);
        const auto primary = queue.advance_one(server, &catalogs.stock_commands);
        ASSERT_TRUE(primary && primary->outcome);
        const auto waiting = queue.advance_one(server, &catalogs.stock_commands);
        ASSERT_TRUE(waiting && waiting->outcome);
        ASSERT_TRUE(queue.waiting());
        EXPECT_EQ(completion->state(), commands::CommandCompletionState::pending);
        // The remaining bytes fit the waiting command, but not the captured rename arguments.
        const std::string message(commands::command_queue_byte_limit - 128, 'x');
        const auto crowded =
            queue.enqueue_error({TmuxErrorCode::io, message}, commands::CommandSource::submitted);
        ASSERT_FALSE(crowded);
        EXPECT_EQ(crowded.error().code, TmuxErrorCode::backpressure);
        if (cancel) {
            queue.clear();
        } else {
            ASSERT_TRUE(server.signal_wait_channel("after-hook-release"));
            const auto resumed = queue.advance_one(server, &catalogs.stock_commands);
            ASSERT_TRUE(resumed && resumed->outcome);
        }
        EXPECT_EQ(completion->state(), cancel ? commands::CommandCompletionState::cancelled
                                              : commands::CommandCompletionState::finished);
        EXPECT_EQ(server.sessions().front().name, std::string(128, 'a'));
        ASSERT_TRUE(queue.empty());
        ASSERT_TRUE(
            queue.enqueue_error({TmuxErrorCode::io, message}, commands::CommandSource::submitted));
    }
}
} // namespace
} // namespace tmux_cxx
