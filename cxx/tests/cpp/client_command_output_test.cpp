#include "client/client_command_output.hpp"
#include "server/api_catalogs.hpp"
#include "server/server_command_queue.hpp"
#include "support/client_terminal.hpp"

#include <tmux_cxx/server/server.hpp>

#include <gtest/gtest.h>
#include <string>
#include <utility>
#include <variant>

namespace tmux_cxx {
/** @brief Command output emits mode transitions once, including effects before a parser failure. */
TEST(HookEvents, CommandOutputNotifiesModeChangesWithoutRepeatingOnAppend) {
    Server server;
    const auto session = server.create_session("view-events", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = test::attach_terminal(server, session->id);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(terminal && catalogs);
    auto &queue = ServerCommandQueue::borrow(server);
    while (!queue.empty())
        ASSERT_TRUE(ServerCommandQueue::advance_one(server, catalogs->stock_commands));
    ASSERT_TRUE(ClientCommandOutput::deliver(
        server, terminal->client,
        commands::CommandOutcome{"first\n", commands::ClientContinuation::unchanged}));
    const auto entered = ServerCommandQueue::advance_one(server, catalogs->stock_commands);
    ASSERT_TRUE(entered && entered->hook);
    EXPECT_EQ(entered->hook->description.name, "pane-mode-changed");
    EXPECT_EQ(std::get<PaneHookSubject>(entered->hook->subject).id, session->pane);
    ASSERT_TRUE(queue.empty());
    ASSERT_TRUE(ClientCommandOutput::deliver(
        server, terminal->client,
        commands::CommandOutcome{"second\n", commands::ClientContinuation::unchanged}));
    EXPECT_TRUE(queue.empty());
    ASSERT_TRUE(server.cancel_copy_mode(session->pane));
    ASSERT_TRUE(server.enter_copy_mode(session->pane));
    while (!queue.empty())
        ASSERT_TRUE(ServerCommandQueue::advance_one(server, catalogs->stock_commands));
    ASSERT_TRUE(ClientCommandOutput::deliver(
        server, terminal->client,
        commands::CommandOutcome{std::string(65537, 'x'),
                                 commands::ClientContinuation::unchanged}));
    EXPECT_TRUE(queue.empty());
    EXPECT_TRUE(std::holds_alternative<ProgramHistorySource>(
        server.copy_mode(session->pane)->mode->source));
    std::string queries;
    for (unsigned index = 0; index != 15000; ++index)
        queries += "\x1b[6n";
    ASSERT_TRUE(ClientCommandOutput::deliver(
        server, terminal->client,
        commands::CommandOutcome{std::move(queries), commands::ClientContinuation::unchanged}));
    const auto replaced = ServerCommandQueue::advance_one(server, catalogs->stock_commands);
    ASSERT_TRUE(replaced && replaced->hook);
    EXPECT_EQ(replaced->hook->description.name, "pane-mode-changed");
    EXPECT_TRUE(queue.empty());
    const auto view = server.copy_mode(session->pane);
    ASSERT_TRUE(view && view->mode);
    EXPECT_FALSE(std::get<CommandOutputSource>(view->mode->source).complete);
    ASSERT_TRUE(server.kill_session(session->id));
    const auto cleared = ServerCommandQueue::advance_one(server, catalogs->stock_commands);
    ASSERT_TRUE(cleared && cleared->hook);
    ASSERT_EQ(cleared->hook->description.name, "pane-mode-changed");
    EXPECT_EQ(std::get<PaneHookSubject>(cleared->hook->subject).id, session->pane);
    const auto closed = ServerCommandQueue::advance_one(server, catalogs->stock_commands);
    ASSERT_TRUE(closed && closed->hook);
    EXPECT_EQ(closed->hook->description.name, "session-closed");
    EXPECT_TRUE(queue.empty());
}
} // namespace tmux_cxx
