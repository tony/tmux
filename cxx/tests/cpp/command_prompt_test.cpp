#include "client/client_command_queue.hpp"
#include "client/client_terminal_routing.hpp"
#include "client/client_view_refresh.hpp"
#include "client/stock_client_lifecycle.hpp"
#include "commands/command_list.hpp"
#include "commands/command_queue.hpp"
#include "server/api_catalogs.hpp"
#include "session/session_activity.hpp"
#include "support/client_commands.hpp"
#include "support/client_terminal.hpp"

#include <tmux_cxx/server/server.hpp>

#include <array>
#include <chrono>
#include <gtest/gtest.h>
#include <optional>
#include <poll.h>
#include <string>
#include <string_view>
#include <unistd.h>

namespace tmux_cxx {
/** @brief Keep same-read suffix keys behind queued opening, editing, and submitted commands. */
TEST(CommandPrompt, RoutesOwnedTerminalInputThroughItsCommandRoot) {
    Server server;
    const auto session = server.create_session("prompt-routing", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = test::attach_terminal(server, session->id);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(terminal && catalogs);
    const auto queue = ClientCommandQueue::borrow(server, terminal->client);
    ASSERT_TRUE(queue);
    const std::string input = "\x02:set-buffer -b accepted yes\r\x02%";
    ASSERT_EQ(::write(terminal->master.get(), input.data(), input.size()),
              static_cast<ssize_t>(input.size()));
    /** @brief Advance actual terminal input without waiting for another descriptor event. */
    const auto route = [&](short events = 0) {
        return ClientTerminalRouting::route_ready_io(server, terminal->client, events, 0,
                                                     TerminalKeyDecoder::Clock::now());
    };
    ASSERT_EQ(route(POLLIN), ClientTerminalRouteOutcome::routed);
    ASSERT_FALSE(queue->get().empty());
    EXPECT_FALSE(queue->get().waiting());
    EXPECT_FALSE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
    ASSERT_TRUE(test::next_command_event(queue->get(), server));
    EXPECT_TRUE(queue->get().waiting());
    EXPECT_TRUE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    EXPECT_FALSE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
    EXPECT_FALSE(server.read_paste_buffer("accepted"));
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.panes(session->window)->size(), 1U);
    const auto resumed = test::next_command_event(queue->get(), server);
    ASSERT_TRUE(resumed && resumed->outcome);
    EXPECT_FALSE(resumed->list_finished);
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.panes(session->window)->size(), 1U);
    const auto submitted = test::next_command_event(queue->get(), server);
    ASSERT_TRUE(submitted && submitted->outcome);
    EXPECT_TRUE(submitted->list_finished);
    EXPECT_EQ(*server.read_paste_buffer("accepted"), "yes");
    EXPECT_TRUE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    ASSERT_TRUE(test::advance_client_commands(server, terminal->client));
    EXPECT_EQ(server.panes(session->window)->size(), 2U);
    EXPECT_FALSE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
    EXPECT_TRUE(queue->get().empty());
}

/** @brief A full originating queue still reports bad input and retains its caller and terminal
 * suffix. */
TEST(CommandPrompt, FullOriginQueuePreservesCallerAfterBadInput) {
    for (const bool clientless : {false, true}) {
        SCOPED_TRACE(clientless);
        Server server;
        const auto session = server.create_session("prompt-full", "/bin/cat");
        ASSERT_TRUE(session);
        const auto terminal = test::attach_terminal(server, session->id);
        const auto catalogs = build_server_api_catalogs();
        const auto external = StockClientLifecycle::accept(server);
        ASSERT_TRUE(terminal && catalogs && external);
        const auto parent = commands::CommandList::from_control_text(
            catalogs->stock_commands, "command-prompt; set-buffer -b caller retained");
        const auto filler = commands::CommandList::from_control_text(
            catalogs->stock_commands, "set-buffer -b unrelated later");
        ASSERT_TRUE(parent && filler);
        commands::CommandQueue queue;
        const auto root =
            queue.enqueue_observed(*parent, {clientless ? std::nullopt : std::optional{*external}},
                                   commands::CommandSource::submitted);
        ASSERT_TRUE(root);
        for (std::size_t index = parent->size(); index < commands::command_queue_item_limit;
             ++index)
            ASSERT_TRUE(queue.enqueue(*filler, {}, commands::CommandSource::submitted));
        ASSERT_TRUE(test::next_command_event(queue, server));
        ASSERT_TRUE(queue.waiting());
        const std::string input = "missing-prompt-command\r\x02%";
        ASSERT_EQ(::write(terminal->master.get(), input.data(), input.size()),
                  static_cast<ssize_t>(input.size()));
        ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, POLLIN, 0),
                  ClientTerminalRouteOutcome::routed);
        const auto diagnostic = test::next_command_event(queue, server);
        ASSERT_TRUE(diagnostic);
        ASSERT_TRUE(diagnostic->outcome);
        EXPECT_TRUE(diagnostic->outcome->output.empty());
        ASSERT_TRUE(ClientViewRefresh::queue_invalidated(server).empty());
        ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, 0, POLLOUT),
                  ClientTerminalRouteOutcome::routed);
        std::array<char, 8192> displayed{};
        const auto read = ::read(terminal->master.get(), displayed.data(), displayed.size());
        ASSERT_GT(read, 0);
        EXPECT_NE(
            std::string_view(displayed.data(), static_cast<std::size_t>(read)).find("unsupported"),
            std::string_view::npos);
        EXPECT_FALSE(diagnostic->list_finished);
        EXPECT_EQ(root->state(), commands::CommandCompletionState::pending);
        ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, 0, 0),
                  ClientTerminalRouteOutcome::routed);
        ASSERT_TRUE(test::advance_client_commands(server, terminal->client));
        EXPECT_EQ(server.panes(session->window)->size(), 1U);
        const auto caller = test::next_command_event(queue, server);
        ASSERT_TRUE(caller && caller->outcome);
        EXPECT_TRUE(caller->list_finished);
        EXPECT_EQ(*server.read_paste_buffer("caller"), "retained");
        EXPECT_FALSE(server.read_paste_buffer("unrelated"));
        EXPECT_TRUE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
        ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, 0, 0),
                  ClientTerminalRouteOutcome::routed);
        ASSERT_TRUE(test::advance_client_commands(server, terminal->client));
        EXPECT_EQ(server.panes(session->window)->size(), 2U);
        EXPECT_EQ(root->state(), commands::CommandCompletionState::finished);
        EXPECT_FALSE(queue.empty());
    }
}

/** @brief Observe the exact prompt root through earlier waiting work and waiting descendants. */
TEST(CommandPrompt, WaitingRootsRetainInputWhileOtherQueuesProgress) {
    Server server;
    const auto session = server.create_session("prompt-wait", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = test::attach_terminal(server, session->id);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(terminal && catalogs);
    const auto own = ClientCommandQueue::borrow(server, terminal->client);
    ASSERT_TRUE(own);
    auto &queue = own->get();
    const auto earlier =
        commands::CommandList::from_control_text(catalogs->stock_commands, "wait-for opening");
    ASSERT_TRUE(earlier);
    ASSERT_TRUE(queue.enqueue(*earlier, {terminal->client}, commands::CommandSource::submitted));
    ASSERT_TRUE(test::next_command_event(queue, server));
    const std::string input = "\x02:wait-for released; set-buffer -b waited yes\r\x02%";
    ASSERT_EQ(::write(terminal->master.get(), input.data(), input.size()),
              static_cast<ssize_t>(input.size()));
    /** @brief Route retained bytes through the actual terminal and immutable command catalog. */
    const auto route = [&](short events = 0) {
        return ClientTerminalRouting::route_ready_io(server, terminal->client, events, 0,
                                                     TerminalKeyDecoder::Clock::now());
    };
    ASSERT_EQ(route(POLLIN), ClientTerminalRouteOutcome::routed);
    EXPECT_TRUE(queue.waiting());
    EXPECT_FALSE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
    commands::CommandQueue other;
    const auto open =
        commands::CommandList::from_control_text(catalogs->stock_commands, "wait-for -S opening");
    ASSERT_TRUE(open);
    ASSERT_TRUE(other.enqueue(*open, {}, commands::CommandSource::submitted));
    ASSERT_TRUE(other.advance_one(server, &catalogs->stock_commands));
    const auto prior_finished = test::next_command_event(queue, server);
    ASSERT_TRUE(prior_finished && prior_finished->list_finished);
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    EXPECT_FALSE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
    ASSERT_TRUE(test::next_command_event(queue, server));
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    ASSERT_TRUE(test::next_command_event(queue, server));
    ASSERT_TRUE(test::next_command_event(queue, server));
    EXPECT_TRUE(queue.waiting());
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.panes(session->window)->size(), 1U);
    EXPECT_FALSE(server.read_paste_buffer("waited"));
    const auto release = commands::CommandList::from_control_text(
        catalogs->stock_commands, "set-buffer -b concurrent yes; wait-for -S released");
    ASSERT_TRUE(release);
    ASSERT_TRUE(other.enqueue(*release, {}, commands::CommandSource::submitted));
    ASSERT_TRUE(other.advance_one(server, &catalogs->stock_commands));
    EXPECT_EQ(*server.read_paste_buffer("concurrent"), "yes");
    ASSERT_TRUE(other.advance_one(server, &catalogs->stock_commands));
    ASSERT_TRUE(test::next_command_event(queue, server));
    EXPECT_EQ(server.panes(session->window)->size(), 1U);
    const auto completed = test::next_command_event(queue, server);
    ASSERT_TRUE(completed && completed->list_finished);
    EXPECT_EQ(*server.read_paste_buffer("waited"), "yes");
    ASSERT_EQ(route(), ClientTerminalRouteOutcome::routed);
    ASSERT_TRUE(test::advance_client_commands(server, terminal->client));
    EXPECT_EQ(server.panes(session->window)->size(), 2U);
    EXPECT_TRUE(queue.empty());
}

/** @brief Capture the selected terminal's target without fabricating an invoking client identity.
 */
TEST(CommandPrompt, CapturesTargetWithoutChangingClientlessOrigin) {
    Server server;
    const auto session = server.create_session("captured", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = test::attach_terminal(server, session->id);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(terminal && catalogs);
    const auto parent =
        commands::CommandList::from_control_text(catalogs->stock_commands, "command-prompt");
    ASSERT_TRUE(parent);
    commands::CommandQueue queue;
    ASSERT_TRUE(queue.enqueue(*parent, {}, commands::CommandSource::submitted));
    ASSERT_TRUE(test::next_command_event(queue, server));
    const auto other = server.create_session("other", "/bin/cat");
    ASSERT_TRUE(other);
    const std::string input = "new-window -d -n retained /bin/cat; attach-session -t other\r";
    ASSERT_EQ(::write(terminal->master.get(), input.data(), input.size()),
              static_cast<ssize_t>(input.size()));
    ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    SessionActivity::record(server, other->id);
    ASSERT_TRUE(test::next_command_event(queue, server));
    const auto created = test::next_command_event(queue, server);
    ASSERT_TRUE(created && created->outcome);
    EXPECT_EQ(server.window_links(session->id)->size(), 2U);
    EXPECT_EQ(server.window_links(other->id)->size(), 1U);
    const auto attach = test::next_command_event(queue, server);
    ASSERT_TRUE(attach);
    ASSERT_FALSE(attach->outcome);
    EXPECT_EQ(attach->outcome.error().code, TmuxErrorCode::invalid_argument);
    EXPECT_TRUE(attach->list_finished);
    EXPECT_EQ(server.clients().front().session, session->id);
}

/** @brief Incomplete editor keys advertise a decoder deadline without forcing another routing turn.
 */
TEST(CommandPrompt, IncompleteEditorKeysAwaitTheirDeadline) {
    using namespace std::chrono_literals;
    Server server;
    const auto session = server.create_session("prompt-escape", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = test::attach_terminal(server, session->id);
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(terminal && catalogs);
    const auto queue = ClientCommandQueue::borrow(server, terminal->client);
    const auto prompt =
        commands::CommandList::from_control_text(catalogs->stock_commands, "command-prompt");
    ASSERT_TRUE(queue && prompt);
    ASSERT_TRUE(
        queue->get().enqueue(*prompt, {terminal->client}, commands::CommandSource::submitted));
    ASSERT_TRUE(test::next_command_event(queue->get(), server));
    const auto start = TerminalKeyDecoder::Clock::time_point{};
    ASSERT_EQ(::write(terminal->master.get(), "\x1b", 1), 1);
    ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, POLLIN, 0, start),
              ClientTerminalRouteOutcome::routed);
    auto route = ClientTerminalRouting::capture(server).front();
    EXPECT_FALSE(route.key_routing_deferred);
    EXPECT_EQ(route.key_deadline, start + 10ms);
    ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, 0, 0, start + 10ms),
              ClientTerminalRouteOutcome::routed);
    route = ClientTerminalRouting::capture(server).front();
    EXPECT_FALSE(route.key_routing_deferred);
    EXPECT_FALSE(route.key_deadline);
    const auto cancelled = test::next_command_event(queue->get(), server);
    ASSERT_TRUE(cancelled && cancelled->outcome);
    EXPECT_TRUE(cancelled->list_finished);
    EXPECT_TRUE(queue->get().empty());
    EXPECT_FALSE(server.pane_pty_write_pending(session->pane));
}

/** @brief Reject undeclared command-prompt forms before creating or replacing an editor. */
TEST(CommandPrompt, DeclaresOnlyDefaultPromptSyntax) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    EXPECT_TRUE(catalogs->default_key_bindings.contains("prefix", key_table::KeyCode{':'}));
    EXPECT_TRUE(
        commands::CommandList::from_control_text(catalogs->stock_commands, "command-prompt"));
    for (const auto text :
         {"command-prompt -b", "command-prompt -t 1", "command-prompt template"}) {
        const auto list = commands::CommandList::from_control_text(catalogs->stock_commands, text);
        ASSERT_FALSE(list);
        EXPECT_EQ(list.error().code, TmuxErrorCode::unsupported);
    }
}
} // namespace tmux_cxx
