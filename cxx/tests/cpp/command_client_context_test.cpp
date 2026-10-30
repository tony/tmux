#include "client/client_command_queue.hpp"
#include "client/operations/attach_session_command.hpp"
#include "client/operations/detach_client_key_binding.hpp"
#include "client/stock_client_lifecycle.hpp"
#include "commands/command_registry.hpp"
#include "protocol/native/operation_registry.hpp"
#include "server/api_catalogs.hpp"
#include "wait_channel/wait_for_command.hpp"

#include <tmux_cxx/server/server.hpp>

#include <array>
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <utility>
#include <variant>

namespace tmux_cxx {
/** @brief Clientless mode commands insert into their owning queue before later roots without
 * fabricating terminal-input ownership. */
TEST(CommandClientContext, ClientlessModeCommandsUseOrderedAdmission) {
    Server server;
    const auto session = server.create_session("mode-command", "/bin/cat");
    ASSERT_TRUE(session);
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto body = commands::CommandList::from_control_text(catalog, "set-buffer -b order mode");
    const auto later =
        commands::CommandList::from_control_text(catalog, "set-buffer -b order later");
    ASSERT_TRUE(body && later);
    /** @brief Admit the mode command body in the callback's existing server-owned queue. */
    auto callback =
        [body = *body](commands::CommandInvocation &invocation) -> Result<commands::CommandReply> {
        const auto selected =
            commands::resolve_default_command_target(invocation.server, invocation.context);
        if (!selected)
            return std::unexpected(selected.error());
        key_table::KeyBindingInvocation binding{
            invocation.server,
            std::nullopt,
            {selected->session, selected->window_link, selected->window, selected->pane},
            std::nullopt,
            false,
            invocation.command_catalog,
            &invocation};
        const auto admitted = ClientCommandQueue::admit_key_commands(binding, body);
        if (!admitted)
            return std::unexpected(admitted.error());
        return commands::CommandReply{commands::CommandOutcome{}};
    };
    commands::CommandQueue queue;
    const auto root = queue.enqueue_callback(std::move(callback), body->retained_bytes(), {},
                                             commands::CommandSource::submitted);
    ASSERT_TRUE(root);
    ASSERT_TRUE(queue.enqueue(*later, {}, commands::CommandSource::submitted));
    const auto admitted = queue.advance_one(server, &catalog);
    ASSERT_TRUE(admitted && admitted->outcome);
    EXPECT_NE(root->state(), commands::CommandCompletionState::finished);
    const auto inserted = queue.advance_one(server, &catalog);
    ASSERT_TRUE(inserted && inserted->outcome);
    EXPECT_EQ(server.read_paste_buffer("order"), "mode");
    EXPECT_EQ(root->state(), commands::CommandCompletionState::finished);
    const auto tail = queue.advance_one(server, &catalog);
    ASSERT_TRUE(tail && tail->outcome);
    EXPECT_EQ(server.read_paste_buffer("order"), "later");
    EXPECT_TRUE(queue.empty());
}

/** @brief Unowned clientless work and stale client identities reject before key-command admission
 * or detachment. */
TEST(CommandClientContext, KeyCommandsRequireLiveClientOrInsertionOwner) {
    Server server;
    const auto session = server.create_session("key-owner", "/bin/cat");
    ASSERT_TRUE(session);
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto body =
        commands::CommandList::from_control_text(catalog, "set-buffer -b rejected yes");
    ASSERT_TRUE(body);
    key_table::KeyBindingInvocation binding{
        server,
        std::nullopt,
        {session->id, session->link, session->window, session->pane},
        std::nullopt};
    const auto unowned = ClientCommandQueue::admit_key_commands(binding, *body);
    ASSERT_FALSE(unowned);
    EXPECT_EQ(unowned.error().code, TmuxErrorCode::invalid_argument);
    const auto detach = DetachClientKeyBinding::execute(binding);
    ASSERT_FALSE(detach);
    EXPECT_EQ(detach.error().code, TmuxErrorCode::invalid_argument);
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    StockClientLifecycle::disconnect(server, *client);
    binding.client = *client;
    const auto stale = ClientCommandQueue::admit_key_commands(binding, *body);
    ASSERT_FALSE(stale);
    EXPECT_EQ(stale.error().code, TmuxErrorCode::not_found);
    /** @brief Reject a stale mode-command client before inserting its body into an active queue. */
    auto callback =
        [body = *body, binding](
            commands::CommandInvocation &invocation) mutable -> Result<commands::CommandReply> {
        binding.ordered_command = &invocation;
        const auto admitted = ClientCommandQueue::admit_key_commands(binding, body);
        if (!admitted)
            return std::unexpected(admitted.error());
        return commands::CommandReply{commands::CommandOutcome{}};
    };
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue_callback(std::move(callback), body->retained_bytes(), {},
                                       commands::CommandSource::submitted));
    const auto rejected = queue.advance_one(server, &catalog);
    ASSERT_TRUE(rejected && !rejected->outcome);
    EXPECT_EQ(rejected->outcome.error().code, TmuxErrorCode::not_found);
    EXPECT_TRUE(queue.empty());
    EXPECT_FALSE(server.read_paste_buffer("rejected"));
}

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
