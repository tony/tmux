#include "client/operations/attach_session_command.hpp"
#include "client/stock_client_lifecycle.hpp"
#include "commands/command_registry.hpp"
#include "protocol/native/operation_registry.hpp"
#include "wait_channel/wait_for_command.hpp"

#include <tmux_cxx/server/server.hpp>

#include <array>
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <utility>
#include <variant>

namespace tmux_cxx {
/** @brief Reject absent, zero, and closed wait clients before consuming signals or acquiring locks.
 */
TEST(CommandClientContext, RejectedWaitsPreserveSignalsAndFreeLocks) {
    Server server;
    const auto closed = StockClientLifecycle::accept(server);
    ASSERT_TRUE(closed);
    StockClientLifecycle::disconnect(server, *closed);
    const std::array<std::optional<ClientId>, 3> clients{std::nullopt, ClientId{}, *closed};
    for (std::size_t index = 0; index < clients.size(); ++index) {
        commands::CommandContext context;
        context.client = clients[index];
        commands::CommandInvocation invocation{server, context};
        const auto expected =
            index == 2 ? TmuxErrorCode::not_found : TmuxErrorCode::invalid_argument;
        const auto signal_name = "context-signal-" + std::to_string(index);
        ASSERT_TRUE(server.signal_wait_channel(signal_name));
        const auto rejected_wait =
            WaitForCommand::execute(invocation, {WaitForCommand::Action::wait, signal_name});
        EXPECT_FALSE(rejected_wait);
        if (!rejected_wait)
            EXPECT_EQ(rejected_wait.error().code, expected);
        auto retained = server.wait_for_signal(signal_name, std::nullopt);
        ASSERT_TRUE(retained);
        const auto remembered = retained->poll();
        ASSERT_TRUE(remembered);
        EXPECT_TRUE(*remembered);

        const auto lock_name = "context-lock-" + std::to_string(index);
        const auto rejected_lock =
            WaitForCommand::execute(invocation, {WaitForCommand::Action::lock, lock_name});
        EXPECT_FALSE(rejected_lock);
        if (!rejected_lock)
            EXPECT_EQ(rejected_lock.error().code, expected);
        auto available = server.lock_wait_channel(lock_name, std::nullopt);
        ASSERT_TRUE(available);
        const auto acquired = available->poll();
        ASSERT_TRUE(acquired);
        EXPECT_TRUE(*acquired);
        ASSERT_TRUE(server.unlock_wait_channel(lock_name));
    }
}

/** @brief Resume an accepted client's wait through clientless signal and unlock commands. */
TEST(CommandClientContext, LiveWaitsPermitClientlessSignalAndUnlock) {
    Server server;
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    commands::CommandContext live;
    live.client = *client;
    commands::CommandInvocation invocation{server, live};
    commands::CommandContext clientless;
    commands::CommandInvocation server_invocation{server, clientless};
    auto waiting =
        WaitForCommand::execute(invocation, {WaitForCommand::Action::wait, "context-live"});
    ASSERT_TRUE(waiting);
    auto *pending = std::get_if<commands::PendingCommand>(&*waiting);
    ASSERT_NE(pending, nullptr);
    ASSERT_TRUE(WaitForCommand::execute(server_invocation,
                                        {WaitForCommand::Action::signal, "context-live"}));
    const auto completed = pending->resume(invocation);
    ASSERT_TRUE(completed);
    ASSERT_TRUE(completed->has_value());
    EXPECT_TRUE((*completed)->output.empty());
    EXPECT_EQ((*completed)->continuation, commands::ClientContinuation::unchanged);
    auto locked =
        WaitForCommand::execute(invocation, {WaitForCommand::Action::lock, "context-live"});
    ASSERT_TRUE(locked);
    EXPECT_TRUE(std::holds_alternative<commands::CommandOutcome>(*locked));
    ASSERT_TRUE(WaitForCommand::execute(server_invocation,
                                        {WaitForCommand::Action::unlock, "context-live"}));
}

/** @brief Preserve attachment's absent-client, stale-client, and incomplete-identification errors.
 */
TEST(CommandClientContext, AttachmentPreservesNativeClientValidation) {
    Server server;
    const auto session = server.create_session("context-attachment", "/bin/cat");
    ASSERT_TRUE(session);
    commands::CommandContext context;
    commands::CommandInvocation invocation{server, context};
    const auto absent = AttachSessionCommand::execute(invocation, {"context-attachment"});
    ASSERT_FALSE(absent);
    EXPECT_EQ(absent.error().code, TmuxErrorCode::invalid_argument);
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    context.client = *client;
    const auto unidentified = AttachSessionCommand::execute(invocation, {"context-attachment"});
    ASSERT_FALSE(unidentified);
    EXPECT_EQ(unidentified.error().code, TmuxErrorCode::unsupported);
    ASSERT_EQ(server.clients().size(), 1U);
    EXPECT_FALSE(server.clients().front().session);
    StockClientLifecycle::disconnect(server, *client);
    const auto closed = AttachSessionCommand::execute(invocation, {"context-attachment"});
    ASSERT_FALSE(closed);
    EXPECT_EQ(closed.error().code, TmuxErrorCode::not_found);
    ASSERT_EQ(server.sessions().size(), 1U);
    EXPECT_EQ(server.sessions().front().id, session->id);
}

/** @brief Reject wait-command registration when its live-client query dependency is missing. */
TEST(CommandClientContext, WaitClientLookupIsDeclared) {
    protocol::native::OperationRegistry operations;
    ASSERT_TRUE(operations.add<WaitForSignal>());
    ASSERT_TRUE(operations.add<SignalWaitChannel>());
    ASSERT_TRUE(operations.add<LockWaitChannel>());
    ASSERT_TRUE(operations.add<UnlockWaitChannel>());
    const auto catalog = std::move(operations).freeze();
    ASSERT_TRUE(catalog);
    commands::CommandRegistry registry;
    ASSERT_TRUE(registry.add<WaitForCommand>());
    EXPECT_FALSE(std::move(registry).freeze(*catalog));
}
} // namespace tmux_cxx
