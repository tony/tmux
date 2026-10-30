#include "client/client_activity.hpp"
#include "commands/command_queue.hpp"
#include "key_table/server_key_tables.hpp"
#include "server/api_catalogs.hpp"
#include "support/client_commands.hpp"
#include "support/client_terminal.hpp"

#include <tmux_cxx/server/server.hpp>

#include <gtest/gtest.h>
#include <poll.h>
#include <unistd.h>

namespace tmux_cxx {
/** @brief Clientless mode bodies capture a client without taking its input or replacing their pane
 * target. */
TEST(RuntimeKeyRouting, ClientlessWaitPreservesEffectiveClientAndTarget) {
    Server server;
    const auto source = server.create_session("source", "/bin/cat");
    const auto other = server.create_session("other", "/bin/cat");
    ASSERT_TRUE(source && other);
    const auto first = test::attach_terminal(server, other->id);
    ASSERT_TRUE(first);
    ASSERT_TRUE(server.bind_key("chosen", "x", "set-buffer -b selected captured-client"));
    ASSERT_TRUE(server.bind_key("root", "x", "set-buffer -b selected current-client"));
    ASSERT_TRUE(server.bind_key("copy-mode", "C-b",
                                "wait-for held; switch-client -T chosen; send-keys -X cancel"));
    ASSERT_TRUE(server.set_window_option(WindowOptionTarget{source->window}, "mode-keys", "emacs"));
    ASSERT_TRUE(server.enter_copy_mode(source->pane));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto body = commands::CommandList::from_control_text(catalog, "send-prefix");
    ASSERT_TRUE(body);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*body,
                              {std::nullopt, commands::CommandTarget{source->id, source->link,
                                                                     source->window, source->pane}},
                              commands::CommandSource::submitted));
    const auto prefix = queue.advance_one(server, &catalog);
    ASSERT_TRUE(prefix && prefix->outcome);
    const auto waiting = queue.advance_one(server, &catalog);
    ASSERT_TRUE(waiting && waiting->outcome);
    ASSERT_TRUE(queue.waiting());
    ASSERT_EQ(::write(first->master.get(), "z", 1), 1);
    ASSERT_EQ(test::route_client_io(server, first->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    EXPECT_TRUE(server.read_pane_text(other->pane)->input_pending);
    const auto recent = test::attach_terminal(server, other->id);
    ASSERT_TRUE(recent);
    ASSERT_TRUE(server.signal_wait_channel("held"));
    for (std::size_t step = 0; step < 8 && !queue.empty(); ++step) {
        const auto event = queue.advance_one(server, &catalog);
        ASSERT_TRUE(event && event->outcome);
    }
    ASSERT_TRUE(queue.empty());
    EXPECT_FALSE(server.copy_mode(source->pane)->mode);
    EXPECT_FALSE(server.read_pane_text(source->pane)->input_pending);
    ASSERT_EQ(::write(first->master.get(), "x", 1), 1);
    ASSERT_EQ(test::route_client_io(server, first->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.read_paste_buffer("selected"), "captured-client");
    ASSERT_EQ(::write(recent->master.get(), "x", 1), 1);
    ASSERT_EQ(test::route_client_io(server, recent->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.read_paste_buffer("selected"), "current-client");
}

/** @brief Mode injection recreates an empty removed mode table without restoring defaults or trying
 * root. */
TEST(RuntimeKeyRouting, RemovedModeTableIsRecreatedForInjection) {
    Server server;
    const auto session = server.create_session("removed-mode", "/bin/cat");
    ASSERT_TRUE(session);
    ASSERT_TRUE(
        server.set_window_option(WindowOptionTarget{session->window}, "mode-keys", "emacs"));
    ASSERT_TRUE(server.enter_copy_mode(session->pane));
    ASSERT_TRUE(server.remove_key_table("copy-mode").value());
    ASSERT_TRUE(server.bind_key("root", "C-b", "set-buffer -b unexpected fallback"));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto body = commands::CommandList::from_control_text(catalog, "send-prefix");
    ASSERT_TRUE(body);
    commands::CommandQueue queue;
    ASSERT_TRUE(
        queue.enqueue(*body,
                      {std::nullopt, commands::CommandTarget{session->id, session->link,
                                                             session->window, session->pane}},
                      commands::CommandSource::submitted));
    const auto event = queue.advance_one(server, &catalog);
    ASSERT_TRUE(event && event->outcome);
    const auto table = ServerKeyTables::borrow(server).find("copy-mode");
    ASSERT_TRUE(table);
    EXPECT_TRUE(table->bindings().empty());
    EXPECT_TRUE(queue.empty());
    EXPECT_FALSE(server.read_paste_buffer("unexpected"));
    EXPECT_TRUE(server.copy_mode(session->pane)->mode);
}

/** @brief Prefix fallback rechecks prefix precedence, and copy-mode misses retry root without
 * re-entering the mode. */
TEST(RuntimeKeyRouting, PrefixAndModeFallbackPreserveSelectionOrdering) {
    Server server;
    const auto session = server.create_session("fallback", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = test::attach_terminal(server, session->id);
    ASSERT_TRUE(terminal);
    ASSERT_TRUE(server.bind_key("root", "x", "set-buffer -b routed root"));
    ASSERT_TRUE(server.bind_key("prefix", "x", "set-buffer -b routed prefix"));
    ASSERT_TRUE(server.unbind_key("prefix", "C-b").value());
    ASSERT_EQ(::write(terminal->master.get(), "\x02\x02x", 3), 3);
    ASSERT_EQ(test::route_client_io(server, terminal->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.read_paste_buffer("routed"), "prefix");
    ASSERT_TRUE(
        server.set_window_option(WindowOptionTarget{session->window}, "mode-keys", "emacs"));
    ASSERT_TRUE(server.enter_copy_mode(session->pane));
    ASSERT_EQ(::write(terminal->master.get(), "x", 1), 1);
    ASSERT_EQ(test::route_client_io(server, terminal->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.read_paste_buffer("routed"), "root");
    EXPECT_TRUE(server.copy_mode(session->pane)->mode);
    EXPECT_FALSE(server.read_pane_text(session->pane)->input_pending);
}

/** @brief Mode binding insertion preserves source ancestry so recursive configuration cannot bypass
 * its limit. */
TEST(RuntimeKeyRouting, ModeBodiesPreserveSourceDepthLimit) {
    Server server;
    const auto session = server.create_session("source-depth", "/bin/cat");
    ASSERT_TRUE(session);
    ASSERT_TRUE(
        server.set_window_option(WindowOptionTarget{session->window}, "mode-keys", "emacs"));
    ASSERT_TRUE(server.enter_copy_mode(session->pane));
    ASSERT_TRUE(server.bind_key("copy-mode", "C-b", "source-file /dev/null"));
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto body = commands::CommandList::from_control_text(catalog, "send-prefix");
    ASSERT_TRUE(body);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(
        *body,
        {std::nullopt,
         commands::CommandTarget{session->id, session->link, session->window, session->pane}, 50},
        commands::CommandSource::submitted));
    const auto prefix = queue.advance_one(server, &catalog);
    ASSERT_TRUE(prefix && prefix->outcome);
    const auto sourced = queue.advance_one(server, &catalog);
    ASSERT_TRUE(sourced);
    ASSERT_FALSE(sourced->outcome);
    EXPECT_EQ(sourced->outcome.error().code, TmuxErrorCode::backpressure);
    EXPECT_EQ(sourced->outcome.error().message, "source-file nesting exceeds 50");
    EXPECT_TRUE(queue.empty());
}
} // namespace tmux_cxx
