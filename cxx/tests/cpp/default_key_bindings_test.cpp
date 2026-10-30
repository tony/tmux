#include "client/stock_client_lifecycle.hpp"
#include "key_table/key_binding.hpp"
#include "server/api_catalogs.hpp"
#include "support/client_commands.hpp"
#include "support/control_client.hpp"
#include "support/pane_output.hpp"

#include <tmux_cxx/server/server.hpp>

#include <gtest/gtest.h>

namespace tmux_cxx {
/** @brief Default splits enter the client FIFO before creating or selecting a pane. */
TEST(DefaultKeyBindings, SplitRunsThroughCommandQueue) {
    Server server;
    const auto session = server.create_session("default-split", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = test::attached_control_client(server, session->id);
    ASSERT_TRUE(client);
    key_table::KeyBindingInvocation invocation{
        .server = server,
        .client = *client,
        .selection = {session->id, session->link, session->window, session->pane}};
    const auto result = ServerApiCatalogs::borrow(server).key_tables.invoke(
        "prefix", key_table::KeyCode{'%'}, invocation);
    ASSERT_TRUE(result && *result);
    EXPECT_EQ(**result, key_table::KeyBindingEffect::client_commands_admitted);
    EXPECT_EQ(server.panes(session->window)->size(), 1U);
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    EXPECT_EQ(server.panes(session->window)->size(), 2U);
}

/** @brief The default send-prefix key honors copy-mode routing instead of writing program bytes. */
TEST(DefaultKeyBindings, SendPrefixUsesCopyMode) {
    Server server;
    const auto session = server.create_session("default-prefix", "printf abcd; exec /bin/cat");
    ASSERT_TRUE(session);
    ASSERT_TRUE(test::await_pane_output(server, session->pane, "abcd"));
    const auto client = test::attached_control_client(server, session->id);
    ASSERT_TRUE(client);
    ASSERT_TRUE(server.set_session_option(session->id, "prefix", "C-a"));
    ASSERT_TRUE(
        server.set_window_option(WindowOptionTarget{session->window}, "mode-keys", "emacs"));
    ASSERT_TRUE(server.enter_copy_mode(session->pane));
    key_table::KeyBindingInvocation invocation{
        .server = server,
        .client = *client,
        .selection = {session->id, session->link, session->window, session->pane}};
    const auto result = ServerApiCatalogs::borrow(server).key_tables.invoke(
        "prefix", key_table::control_key('b'), invocation);
    ASSERT_TRUE(result && *result);
    ASSERT_TRUE(test::advance_client_commands(server, *client));
    const auto mode = server.copy_mode(session->pane);
    ASSERT_TRUE(mode && mode->mode);
    EXPECT_EQ(mode->mode->cursor.column, 0U);
    EXPECT_FALSE(server.read_pane_text(session->pane)->input_pending);
}

/** @brief Default detach requests departure while ready command tails retain their attachment. */
TEST(DefaultKeyBindings, DetachPreservesReadyCommandTail) {
    Server server;
    const auto session = server.create_session("default-detach", "/bin/cat");
    ASSERT_TRUE(session);
    const auto client = test::attached_control_client(server, session->id);
    ASSERT_TRUE(client);
    key_table::KeyBindingInvocation invocation{
        .server = server,
        .client = *client,
        .selection = {session->id, session->link, session->window, session->pane}};
    const auto &catalogs = ServerApiCatalogs::borrow(server);
    ASSERT_TRUE(catalogs.key_tables.invoke("prefix", key_table::KeyCode{'d'}, invocation));
    EXPECT_FALSE(StockClientLifecycle::detach_requested(server, *client));
    const auto tail = commands::CommandList::from_control_text(
        catalogs.stock_commands, "display-message -p '#{session_name}'");
    ASSERT_TRUE(tail);
    const auto queue = ClientCommandQueue::borrow(server, *client);
    ASSERT_TRUE(queue);
    ASSERT_TRUE(queue->get().enqueue(*tail, {*client}, commands::CommandSource::submitted));
    const auto detach = test::next_command_event(queue->get(), server);
    ASSERT_TRUE(detach && detach->outcome);
    EXPECT_TRUE(StockClientLifecycle::detach_requested(server, *client));
    const auto displayed = test::next_command_event(queue->get(), server);
    ASSERT_TRUE(displayed && displayed->outcome);
    EXPECT_EQ(displayed->outcome->output, "default-detach\n");
    EXPECT_TRUE(queue->get().empty());
    ASSERT_TRUE(StockClientLifecycle::complete_detach(server, *client));
    EXPECT_FALSE(server.clients().front().session);
    EXPECT_EQ(server.sessions().front().id, session->id);
}
} // namespace tmux_cxx
