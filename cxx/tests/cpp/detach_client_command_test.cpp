#include "client/client_terminal_routing.hpp"
#include "client/stock_client_lifecycle.hpp"
#include "commands/command_list.hpp"
#include "commands/command_queue.hpp"
#include "server/api_catalogs.hpp"
#include "support/client_terminal.hpp"
#include "support/control_client.hpp"

#include <tmux_cxx/server/server.hpp>

#include <gtest/gtest.h>

namespace tmux_cxx {
namespace {
/** @brief Execute copied stock commands, then complete requested departures as independent
 * connections. */
Result<std::string> run_detach_commands(Server &server, std::string_view text,
                                        commands::CommandContext context = {}) {
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto list = commands::CommandList::from_control_text(catalog, text);
    if (!list)
        return std::unexpected(list.error());
    commands::CommandQueue queue;
    if (auto admitted =
            queue.enqueue(*list, std::move(context), commands::CommandSource::submitted);
        !admitted)
        return std::unexpected(admitted.error());
    std::string output;
    while (auto event = queue.advance_one(server, &catalog)) {
        if (!event->outcome)
            return std::unexpected(event->outcome.error());
        output += event->outcome->output;
    }
    std::optional<TmuxError> restoration_error;
    for (const auto &client : server.clients()) {
        if (!StockClientLifecycle::detach_requested(server, client.id))
            continue;
        if (auto detached = StockClientLifecycle::complete_detach(server, client.id);
            !detached && !restoration_error)
            restoration_error = detached.error();
    }
    if (restoration_error)
        return std::unexpected(*restoration_error);
    return output;
}
} // namespace

/** @brief Detachment prefers the invoking attachment and preserves sessions, caller targets, and
 * successful trailing commands. */
TEST(DetachClientCommand, InvokingClientLeavesPersistentSession) {
    Server server;
    const auto first = server.create_session("first", "/bin/cat");
    const auto second = server.create_session("second", "/bin/cat");
    ASSERT_TRUE(first && second);
    const auto client = test::attached_control_client(server, first->id);
    const auto other = test::attached_control_client(server, second->id);
    ASSERT_TRUE(client && other);
    commands::CommandContext context;
    context.client = *client;
    context.current =
        commands::CommandTarget{second->id, second->link, second->window, second->pane};
    const auto detached = run_detach_commands(
        server, "detach; set-buffer -b after kept; display-message -p '#{session_name}'", context);
    ASSERT_TRUE(detached) << detached.error().message;
    const auto clients = server.clients();
    ASSERT_EQ(clients.size(), 2U);
    EXPECT_FALSE(clients[0].session);
    EXPECT_EQ(clients[0].detached_from, "first");
    EXPECT_EQ(clients[1].session, second->id);
    EXPECT_TRUE(StockClientLifecycle::departure(server, *client));
    EXPECT_EQ(*detached, "second\n");
    EXPECT_EQ(server.read_paste_buffer("after"), "kept");
    ASSERT_EQ(server.sessions().size(), 2U);
    EXPECT_EQ(server.sessions()[0].name, "first");
    EXPECT_EQ(server.sessions()[1].name, "second");
    EXPECT_EQ(context.current->session, second->id);
}

/** @brief Clientless invocation selects recent attachment independently of queued entity targets;
 * stale invoking identities reject before detaching another client. */
TEST(DetachClientCommand, SelectsLiveActivityFallback) {
    Server server;
    const auto first = server.create_session("first", "/bin/cat");
    const auto second = server.create_session("second", "/bin/cat");
    ASSERT_TRUE(first && second);
    const auto older = test::attached_control_client(server, first->id);
    const auto recent = test::attached_control_client(server, second->id);
    ASSERT_TRUE(older && recent);
    const auto stale = StockClientLifecycle::accept(server);
    ASSERT_TRUE(stale);
    StockClientLifecycle::disconnect(server, *stale);
    commands::CommandContext context;
    context.client = *stale;
    const auto rejected = run_detach_commands(server, "detach-client", context);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, TmuxErrorCode::not_found);
    context.client.reset();
    context.current = commands::CommandTarget{first->id, first->link, first->window, first->pane};
    ASSERT_TRUE(run_detach_commands(server, "detach-client", context));
    const auto clients = server.clients();
    ASSERT_EQ(clients.size(), 2U);
    EXPECT_EQ(clients[0].session, first->id);
    EXPECT_FALSE(clients[1].session);
    const auto command_client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(command_client);
    context.client = *command_client;
    ASSERT_TRUE(run_detach_commands(server, "detach-client", context));
    EXPECT_FALSE(server.clients()[0].session);
}

/** @brief Session selection overrides all-other selection, absent sessions do nothing, and bulk
 * detachment preserves successful trailing commands. */
TEST(DetachClientCommand, SelectsSessionOrOtherClients) {
    for (const std::string flags : {"-a", "-s second", "-as second", "-s absent"}) {
        SCOPED_TRACE(flags);
        Server server;
        const auto first = server.create_session("first", "/bin/cat");
        const auto second = server.create_session("second", "/bin/cat");
        ASSERT_TRUE(first && second);
        const auto caller = test::attached_control_client(server, first->id);
        const auto sibling = test::attached_control_client(server, first->id);
        const auto other = test::attached_control_client(server, second->id);
        ASSERT_TRUE(caller && sibling && other);
        commands::CommandContext context;
        context.client = *caller;
        const auto detached = run_detach_commands(
            server, "detach-client " + flags + "; set-buffer -b tail kept", context);
        ASSERT_TRUE(detached) << detached.error().message;
        const auto clients = server.clients();
        ASSERT_EQ(clients.size(), 3U);
        EXPECT_EQ(clients[0].session, first->id);
        EXPECT_EQ(clients[1].session.has_value(), flags != "-a");
        EXPECT_EQ(clients[2].session.has_value(), flags == "-s absent");
        EXPECT_EQ(server.read_paste_buffer("tail"), "kept");
        EXPECT_EQ(server.sessions().size(), 2U);
    }
}

/** @brief Missing attachments and unsupported syntax reject before mutations, including a whole
 * command list whose later detach request is invalid. */
TEST(DetachClientCommand, RejectionPreservesAttachmentsAndBuffers) {
    Server server;
    const auto session = server.create_session("persistent", "/bin/cat");
    ASSERT_TRUE(session);
    for (const std::string flags : {"", " -a", " -s absent", " -s persistent"}) {
        const auto absent = run_detach_commands(server, "detach-client" + flags);
        ASSERT_FALSE(absent);
        EXPECT_EQ(absent.error().code, TmuxErrorCode::not_found);
    }
    const auto client = test::attached_control_client(server, session->id);
    ASSERT_TRUE(client);
    for (const std::string flags : {"-P", "-E command", "-t client", "extra", "-s", "-s ''"}) {
        SCOPED_TRACE(flags);
        const auto rejected =
            run_detach_commands(server, "set-buffer -b rejected never; detach-client " + flags);
        EXPECT_FALSE(rejected);
        EXPECT_FALSE(server.read_paste_buffer("rejected"));
        EXPECT_EQ(server.clients()[0].session, session->id);
    }
}

/** @brief One connection's restoration error preserves accepted command tails and other departures.
 */
TEST(DetachClientCommand, RestorationFailurePreservesPartialEffects) {
    Server server;
    const auto session = server.create_session("restoration", "/bin/cat");
    ASSERT_TRUE(session);
    const auto first = test::attached_control_client(server, session->id);
    auto broken = test::attach_terminal(server, session->id);
    const auto last = test::attached_control_client(server, session->id);
    ASSERT_TRUE(first && broken && last);
    broken->master = {};
    const auto detached =
        run_detach_commands(server, "detach-client -s restoration; set-buffer -b completed kept");
    ASSERT_FALSE(detached);
    EXPECT_EQ(detached.error().code, TmuxErrorCode::io);
    const auto clients = server.clients();
    ASSERT_EQ(clients.size(), 3U);
    EXPECT_FALSE(clients[0].session);
    EXPECT_EQ(clients[1].session, session->id);
    EXPECT_FALSE(clients[2].session);
    EXPECT_EQ(server.read_paste_buffer("completed"), "kept");
    EXPECT_TRUE(StockClientLifecycle::detach_requested(server, broken->client));
    EXPECT_TRUE(ClientTerminalRouting::capture(server).empty());
    EXPECT_EQ(ClientTerminalRouting::route_ready_io(server, broken->client, 0, 0),
              ClientTerminalRouteOutcome::superseded);
    EXPECT_EQ(server.sessions().size(), 1U);
}
} // namespace tmux_cxx
