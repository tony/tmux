#include "client/stock_client_lifecycle.hpp"
#include "commands/command_registry.hpp"
#include "protocol/native/operation_registry.hpp"
#include "server/api_catalogs.hpp"
#include "session/operations/has_session_command.hpp"
#include "session/operations/kill_session_command.hpp"
#include "session/session_event_reader.hpp"

#include <tmux_cxx/server/server.hpp>

#include <gtest/gtest.h>

namespace tmux_cxx {
/** @brief Startup rejects lifecycle commands missing their declared lookup or deletion operation.
 */
TEST(SessionCommands, LifecycleDependenciesAreRequired) {
    for (const bool lookup_only : {false, true}) {
        protocol::native::OperationRegistry operations;
        if (lookup_only) {
            ASSERT_TRUE(operations.add<ListSessions>());
        } else {
            ASSERT_TRUE(operations.add<KillSession>());
        }
        const auto native = std::move(operations).freeze();
        ASSERT_TRUE(native);
        commands::CommandRegistry deletion;
        ASSERT_TRUE(deletion.add<KillSessionCommand>());
        EXPECT_FALSE(std::move(deletion).freeze(*native));
        if (!lookup_only) {
            commands::CommandRegistry existence;
            ASSERT_TRUE(existence.add<HasSessionCommand>());
            EXPECT_FALSE(std::move(existence).freeze(*native));
        }
    }
}

/** @brief Session existence commands observe current exact targets without advancing metadata. */
TEST(SessionCommands, ExistenceUsesLiveExactTargets) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto session = server.create_session("queried", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    commands::CommandContext command_context{*client};
    commands::CommandInvocation invocation{server, command_context};
    const auto before = SessionEventReader::observe_sessions(server);
    for (const std::string spelling : {"has-session", "has"}) {
        const std::vector<std::string> arguments{spelling, "-t", "queried"};
        const auto found = catalogs->stock_commands.invoke(invocation, arguments);
        ASSERT_TRUE(found) << (found ? "" : found.error().message);
        const auto *outcome = std::get_if<commands::CommandOutcome>(&*found);
        ASSERT_NE(outcome, nullptr);
        EXPECT_TRUE(outcome->output.empty());
        EXPECT_EQ(outcome->continuation, commands::ClientContinuation::unchanged);
    }
    const std::vector<std::string> identity{"has", "-t", "$" + std::to_string(session->id.value)};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, identity));
    EXPECT_EQ(SessionEventReader::observe_sessions(server).next_event.next_sequence,
              before.next_event.next_sequence);
    EXPECT_FALSE(server.clients().front().session.has_value());

    ASSERT_TRUE(server.rename_session(session->id, "renamed-query"));
    const std::vector<std::string> stale{"has-session", "-t", "queried"};
    const auto absent = catalogs->stock_commands.invoke(invocation, stale);
    ASSERT_FALSE(absent);
    EXPECT_EQ(absent.error().code, TmuxErrorCode::not_found);
    const std::vector<std::string> renamed{"has-session", "-t", "renamed-query"};
    ASSERT_TRUE(catalogs->stock_commands.invoke(invocation, renamed));
}

/** @brief Exact stock deletion preserves linked windows and rejects unsupported forms before
 * effects. */
TEST(SessionCommands, DeletionPreservesOtherMemberships) {
    auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto removed = server.create_session("removed", "/bin/cat");
    const auto survivor = server.create_session("survivor", "/bin/cat");
    ASSERT_TRUE(removed);
    ASSERT_TRUE(survivor);
    const auto shared = server.link_window(removed->window, survivor->id, 3);
    ASSERT_TRUE(shared);
    const auto client = StockClientLifecycle::accept(server);
    ASSERT_TRUE(client);
    commands::CommandContext command_context{*client};
    commands::CommandInvocation invocation{server, command_context};
    const auto before = SessionEventReader::observe_sessions(server);
    for (const std::vector<std::string> &arguments :
         {std::vector<std::string>{"kill-session"},
          {"kill-session", "-a", "-t", "survivor"},
          {"kill-session", "-C", "-t", "removed"},
          {"kill-session", "-g", "-t", "removed"},
          {"kill-session", "-t", "removed", "trailing"},
          {"has-session", "-t", "removed", "-t", "survivor"}}) {
        const auto rejected = catalogs->stock_commands.invoke(invocation, arguments);
        ASSERT_FALSE(rejected);
        EXPECT_EQ(rejected.error().code, TmuxErrorCode::invalid_argument);
        EXPECT_EQ(SessionEventReader::observe_sessions(server).next_event.next_sequence,
                  before.next_event.next_sequence);
        EXPECT_EQ(server.sessions().size(), 2U);
    }
    const std::vector<std::string> destroy{"kill-session", "-t",
                                           "$" + std::to_string(removed->id.value)};
    const auto killed = catalogs->stock_commands.invoke(invocation, destroy);
    ASSERT_TRUE(killed) << (killed ? "" : killed.error().message);
    const auto *outcome = std::get_if<commands::CommandOutcome>(&*killed);
    ASSERT_NE(outcome, nullptr);
    EXPECT_TRUE(outcome->output.empty());
    ASSERT_EQ(server.sessions().size(), 1U);
    EXPECT_EQ(server.sessions().front().id, survivor->id);
    const auto retained = server.window(removed->window);
    ASSERT_TRUE(retained);
    EXPECT_EQ(retained->pane, removed->pane);
    const auto links = server.window_links(survivor->id);
    ASSERT_TRUE(links);
    ASSERT_EQ(links->size(), 2U);
    EXPECT_EQ(links->back().id, shared->id);
    const auto events = SessionEventReader::read(server, before.next_event);
    ASSERT_TRUE(events);
    ASSERT_EQ(events->records.size(), 1U);
    const auto *closed = std::get_if<SessionClosedEvent>(&events->records.front().event);
    ASSERT_NE(closed, nullptr);
    EXPECT_EQ(closed->session, removed->id);
    const auto stale = catalogs->stock_commands.invoke(invocation, destroy);
    ASSERT_FALSE(stale);
    EXPECT_EQ(stale.error().code, TmuxErrorCode::not_found);
}
} // namespace tmux_cxx
