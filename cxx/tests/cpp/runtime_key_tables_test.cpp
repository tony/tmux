#include "client/client_command_queue.hpp"
#include "client/client_terminal_routing.hpp"
#include "key_table/key_table_limits.hpp"
#include "key_table/server_key_tables.hpp"
#include "server/api_catalogs.hpp"
#include "support/client_commands.hpp"
#include "support/client_terminal.hpp"
#include "support/control_client.hpp"

#include <tmux_cxx/server/server.hpp>

#include <algorithm>
#include <gtest/gtest.h>
#include <poll.h>
#include <unistd.h>

namespace tmux_cxx {
/** @brief Keys admitted behind a replacement resolve its new body at their FIFO position. */
TEST(RuntimeKeyTables, QueuedKeysObserveEarlierReplacement) {
    Server server;
    const auto session = server.create_session("mutable-keys", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = test::attach_terminal(server, session->id);
    ASSERT_TRUE(terminal);
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto initial = commands::CommandList::from_control_text(
        catalog, "bind-key -T prefix x 'set-buffer -b bound first'");
    ASSERT_TRUE(initial) << initial.error().message;
    const auto queue = ClientCommandQueue::borrow(server, terminal->client);
    ASSERT_TRUE(queue);
    ASSERT_TRUE(
        queue->get().enqueue(*initial, {terminal->client}, commands::CommandSource::submitted));
    ASSERT_TRUE(test::advance_client_commands(server, terminal->client));
    ASSERT_EQ(::write(terminal->master.get(), "\x02x", 2), 2);
    ASSERT_EQ(test::route_client_io(server, terminal->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.read_paste_buffer("bound"), "first");
    const auto replacement = commands::CommandList::from_control_text(
        catalog, "bind-key -T prefix x 'set-buffer -b bound second'");
    ASSERT_TRUE(replacement);
    ASSERT_TRUE(
        queue->get().enqueue(*replacement, {terminal->client}, commands::CommandSource::submitted));
    ASSERT_EQ(::write(terminal->master.get(), "\x02x", 2), 2);
    ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.read_paste_buffer("bound"), "first");
    ASSERT_TRUE(test::advance_client_commands(server, terminal->client));
    EXPECT_EQ(server.read_paste_buffer("bound"), "second");
}

/** @brief Individual removal retains old selection identity without aliasing a recreated table
 * name. */
TEST(RuntimeKeyTables, RecreatedNameDoesNotReplaceRetainedSelection) {
    Server server;
    const auto session = server.create_session("table-identity", "/bin/cat");
    ASSERT_TRUE(session);
    const auto first = test::attach_terminal(server, session->id);
    const auto second = test::attach_terminal(server, session->id);
    ASSERT_TRUE(first && second);
    ASSERT_TRUE(server.bind_key("root", "x", "set-buffer -b selected root"));
    ASSERT_TRUE(server.bind_key("custom", "x", "set-buffer -b selected old"));
    ASSERT_TRUE(server.select_client_key_table(first->client, "custom"));
    const auto old = ServerKeyTables::borrow(server).find("custom");
    ASSERT_TRUE(server.unbind_key("custom", "x").value());
    EXPECT_FALSE(ServerKeyTables::borrow(server).find("custom"));
    ASSERT_TRUE(server.bind_key("custom", "x", "set-buffer -b selected new"));
    EXPECT_NE(ServerKeyTables::borrow(server).find("custom"), old);
    ASSERT_TRUE(server.select_client_key_table(second->client, "custom"));
    ASSERT_EQ(::write(first->master.get(), "x", 1), 1);
    ASSERT_EQ(test::route_client_io(server, first->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.read_paste_buffer("selected"), "root");
    ASSERT_EQ(::write(second->master.get(), "x", 1), 1);
    ASSERT_EQ(test::route_client_io(server, second->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.read_paste_buffer("selected"), "new");
}

/** @brief Whole-table removal resets only clients retaining that exact object, including root
 * recreation. */
TEST(RuntimeKeyTables, WholeRemovalResetsMatchingObjectsOnly) {
    Server server;
    const auto session = server.create_session("table-removal", "/bin/cat");
    ASSERT_TRUE(session);
    const auto old_client = test::attach_terminal(server, session->id);
    const auto new_client = test::attach_terminal(server, session->id);
    ASSERT_TRUE(old_client && new_client);
    ASSERT_TRUE(server.bind_key("custom", "x", "set-buffer -b selected old"));
    ASSERT_TRUE(server.select_client_key_table(old_client->client, "custom"));
    ASSERT_TRUE(server.unbind_key("custom", "x").value());
    ASSERT_TRUE(server.bind_key("custom", "x", "set-buffer -b selected new"));
    ASSERT_TRUE(server.select_client_key_table(new_client->client, "custom"));
    ASSERT_TRUE(server.remove_key_table("custom").value());
    ASSERT_EQ(::write(old_client->master.get(), "x", 1), 1);
    ASSERT_EQ(test::route_client_io(server, old_client->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    EXPECT_FALSE(server.read_pane_text(session->pane)->input_pending);
    ASSERT_EQ(::write(new_client->master.get(), "x", 1), 1);
    ASSERT_EQ(test::route_client_io(server, new_client->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    EXPECT_TRUE(server.read_pane_text(session->pane)->input_pending);
    EXPECT_FALSE(server.read_paste_buffer("selected"));
    auto &tables = ServerKeyTables::borrow(server);
    const auto original_root = tables.find("root");
    ASSERT_TRUE(server.bind_key("root", "x", "set-buffer -b selected root"));
    ASSERT_TRUE(server.unbind_key("root", "x").value());
    EXPECT_EQ(tables.find("root"), original_root);
    ASSERT_TRUE(server.remove_key_table("root").value());
    ASSERT_TRUE(tables.find("root"));
    EXPECT_NE(tables.find("root"), original_root);
    ASSERT_TRUE(server.bind_key("root", "x", "set-buffer -b selected recreated"));
    ASSERT_TRUE(server.unbind_key("root", "x").value());
    EXPECT_FALSE(tables.find("root"));
}

/** @brief Rejected bodies and oversized metadata preserve complete definitions and selected
 * identities. */
TEST(RuntimeKeyTables, InvalidReplacementPreservesExistingBinding) {
    Server server;
    ASSERT_TRUE(server.bind_key("custom", "x", "set-buffer -b kept original", "original note"));
    const auto original = ServerKeyTables::borrow(server).find("custom");
    for (const auto body : {"", "missing-command", "set-buffer -b kept changed; missing-command"})
        EXPECT_FALSE(server.bind_key("custom", "x", body));
    EXPECT_FALSE(server.bind_key("custom", "x", "set-buffer changed", std::string(257, 'n')));
    EXPECT_FALSE(server.bind_key(std::string(129, 'n'), "x", "set-buffer changed"));
    EXPECT_EQ(ServerKeyTables::borrow(server).find("custom"), original);
    const auto snapshot = server.key_tables();
    ASSERT_TRUE(snapshot);
    const auto table = std::ranges::find(snapshot->tables, "custom", &KeyTableSnapshot::name);
    ASSERT_NE(table, snapshot->tables.end());
    ASSERT_EQ(table->bindings.size(), 1U);
    EXPECT_EQ(table->bindings.front().note, "original note");
    EXPECT_EQ(table->bindings.front().commands.front().arguments.back(), "original");
}

/** @brief Unnamed client-retained objects count toward limits until their clients depart. */
TEST(RuntimeKeyTables, RetainedObjectsRemainBoundedAfterNameRemoval) {
    Server server;
    const auto session = server.create_session("retained-limit", "/bin/cat");
    ASSERT_TRUE(session);
    const auto initial = server.key_tables();
    ASSERT_TRUE(initial);
    std::vector<ClientId> clients;
    for (std::size_t index = initial->tables.size(); index < key_table::maximum_tables; ++index) {
        const auto client = test::attached_control_client(server, session->id);
        ASSERT_TRUE(client);
        clients.push_back(*client);
        ASSERT_TRUE(server.bind_key("temporary", "x", "set-buffer value"));
        ASSERT_TRUE(server.select_client_key_table(*client, "temporary"));
        ASSERT_TRUE(server.unbind_key("temporary", "x").value());
    }
    const auto rejected = server.bind_key("one-too-many", "x", "set-buffer value");
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, TmuxErrorCode::backpressure);
    EXPECT_EQ(server.key_tables()->tables.size(), initial->tables.size());
    StockClientLifecycle::disconnect(server, clients.front());
    EXPECT_FALSE(server.select_client_key_table(clients.front(), "prefix"));
    EXPECT_TRUE(server.bind_key("released", "x", "set-buffer value"));
}

/** @brief Storage exhaustion consumes an admitted key instead of waiting on its own freeing command
 * tail. */
TEST(RuntimeKeyTables, FullStorageDoesNotBlockSameClientRemoval) {
    Server server;
    const auto session = server.create_session("table-capacity", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = test::attach_terminal(server, session->id);
    ASSERT_TRUE(terminal);
    ASSERT_TRUE(server.bind_key("selected", "x", "set-buffer unused"));
    ASSERT_TRUE(server.select_client_key_table(terminal->client, "selected"));
    ASSERT_TRUE(server.remove_key_table("root").value());
    const auto initial = server.key_tables();
    ASSERT_TRUE(initial);
    for (std::size_t index = initial->tables.size(); index < key_table::maximum_tables; ++index)
        ASSERT_TRUE(server.bind_key("spare-" + std::to_string(index), "x", "set-buffer unused"));
    ASSERT_EQ(::write(terminal->master.get(), "?", 1), 1);
    ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto tail = commands::CommandList::from_control_text(catalog, "unbind-key -aT spare-127");
    ASSERT_TRUE(tail);
    const auto queue = ClientCommandQueue::borrow(server, terminal->client);
    ASSERT_TRUE(queue);
    ASSERT_TRUE(
        queue->get().enqueue(*tail, {terminal->client}, commands::CommandSource::submitted));
    ASSERT_TRUE(test::advance_client_commands(server, terminal->client));
    EXPECT_TRUE(queue->get().empty());
    EXPECT_FALSE(ServerKeyTables::borrow(server).find("spare-127"));
}

/** @brief Successful attachment resets a custom selection, while a rejected session preserves it.
 */
TEST(RuntimeKeyTables, AttachmentResetsSelectionAfterSuccess) {
    Server server;
    const auto session = server.create_session("attach-table", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = test::attach_terminal(server, session->id);
    ASSERT_TRUE(terminal);
    ASSERT_TRUE(server.bind_key("custom", "x", "set-buffer -b selected custom"));
    ASSERT_TRUE(server.bind_key("root", "x", "set-buffer -b selected root"));
    ASSERT_TRUE(server.select_client_key_table(terminal->client, "custom"));
    EXPECT_FALSE(server.attach_client(terminal->client, SessionId{999999}));
    ASSERT_EQ(::write(terminal->master.get(), "x", 1), 1);
    ASSERT_EQ(test::route_client_io(server, terminal->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.read_paste_buffer("selected"), "custom");
    ASSERT_TRUE(server.select_client_key_table(terminal->client, "custom"));
    ASSERT_TRUE(server.attach_client(terminal->client, session->id));
    ASSERT_EQ(::write(terminal->master.get(), "x", 1), 1);
    ASSERT_EQ(test::route_client_io(server, terminal->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.read_paste_buffer("selected"), "root");
}
} // namespace tmux_cxx
