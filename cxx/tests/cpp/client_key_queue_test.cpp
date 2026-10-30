#include "client/operations/request_client_detach.hpp"
#include "support/client_commands.hpp"
#include "support/client_terminal.hpp"
#include "support/pane_output.hpp"

#include <gtest/gtest.h>
#include <poll.h>

namespace tmux_cxx {
/** @brief Retain key-triggered hook failures without rejecting the primary mutation or caller
 * suffix. */
TEST(ClientKeyOrdering, HookDiagnosticsPreservePrimaryEffects) {
    Server server;
    const auto session = server.create_session("key-diagnostics", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = test::attach_terminal(server, session->id);
    ASSERT_TRUE(terminal);
    ASSERT_TRUE(server.set_hook(SessionHooks{session->id}, "after-rename-session",
                                "has-session -t missing-hook-target"));
    ASSERT_TRUE(server.bind_key(
        "root", "x", "rename-session -t key-diagnostics committed; set-buffer -b caller survived"));
    ASSERT_EQ(::write(terminal->master.get(), "x", 1), 1);
    ASSERT_EQ(test::route_client_io(server, terminal->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.sessions().front().name, "committed");
    const auto suffix = server.read_paste_buffer("caller");
    ASSERT_TRUE(suffix);
    EXPECT_EQ(*suffix, "survived");
    const auto snapshot = server.hook_diagnostics();
    ASSERT_EQ(snapshot.records.size(), 1U);
    const auto &failure = snapshot.records.front();
    EXPECT_EQ(failure.hook, "after-rename-session");
    EXPECT_EQ(failure.error.code, TmuxErrorCode::not_found);
    ASSERT_TRUE(failure.target);
    EXPECT_EQ(failure.target->session, session->id);
    const auto &subject = std::get<CommandHookSnapshot>(failure.subject);
    EXPECT_EQ(subject.name, "rename-session");
    EXPECT_EQ(subject.arguments, std::vector<std::string>{"committed"});
}

/** @brief Resolve a terminal key after earlier waiting commands and before later admissions. */
TEST(ClientKeyOrdering, EarlierSelectionDeterminesTheSplitTarget) {
    Server server;
    const auto session = server.create_session("key-order", "/bin/cat");
    ASSERT_TRUE(session);
    const auto second = server.create_window(session->id, 7, "second", "/bin/cat");
    ASSERT_TRUE(second);
    const auto terminal = test::attach_terminal(server, session->id);
    ASSERT_TRUE(terminal);
    const auto &catalogs = ServerApiCatalogs::borrow(server);
    const auto own = ClientCommandQueue::borrow(server, terminal->client);
    ASSERT_TRUE(own);
    auto &queue = own->get();
    const auto earlier = commands::CommandList::from_control_text(
        catalogs.stock_commands, "wait-for key-order-release; select-window -t :7");
    ASSERT_TRUE(earlier);
    ASSERT_TRUE(queue.enqueue(*earlier, {terminal->client}, commands::CommandSource::submitted));
    ASSERT_TRUE(queue.advance_one(server, &catalogs.stock_commands));
    ASSERT_TRUE(queue.waiting());
    const std::string input = "\x02%";
    ASSERT_EQ(::write(terminal->master.get(), input.data(), input.size()),
              static_cast<ssize_t>(input.size()));
    ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, POLLIN, 0,
                                                    TerminalKeyDecoder::Clock::now()),
              ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.panes(session->window)->size(), 1U);
    EXPECT_EQ(server.panes(second->window)->size(), 1U);
    const auto later = commands::CommandList::from_control_text(
        catalogs.stock_commands, "display-message -p '#{window_panes}'");
    ASSERT_TRUE(later);
    ASSERT_TRUE(queue.enqueue(*later, {terminal->client}, commands::CommandSource::submitted));
    ASSERT_TRUE(server.signal_wait_channel("key-order-release"));
    std::string output;
    for (unsigned step = 0; step < 16 && !queue.empty(); ++step) {
        const auto event = queue.advance_one(server, &catalogs.stock_commands);
        ASSERT_TRUE(event && event->outcome);
        output += event->outcome->output;
    }
    EXPECT_TRUE(queue.empty());
    EXPECT_EQ(server.panes(session->window)->size(), 1U);
    EXPECT_EQ(server.panes(second->window)->size(), 2U);
    EXPECT_EQ(output, "2\n");
}

/** @brief Keep ASCII batching within one admission burst and leave undecoded suffixes behind later
 * commands. */
TEST(ClientKeyOrdering, BatchingRespectsAdmissionsAndUndecodedSuffixes) {
    for (const bool undecoded_suffix : {false, true}) {
        SCOPED_TRACE(undecoded_suffix);
        Server server;
        const auto session = server.create_session("key-batches", "/bin/cat");
        ASSERT_TRUE(session);
        const auto second = server.create_window(session->id, 7, "second", "/bin/cat");
        ASSERT_TRUE(second);
        const auto terminal = test::attach_terminal(server, session->id);
        ASSERT_TRUE(terminal);
        const auto own = ClientCommandQueue::borrow(server, terminal->client);
        ASSERT_TRUE(own);
        const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
        const auto selection =
            commands::CommandList::from_control_text(catalog, "select-window -t :7");
        ASSERT_TRUE(selection);
        const std::string first = undecoded_suffix ? std::string(64, 'a') + "second\n" : "first\n";
        ASSERT_EQ(::write(terminal->master.get(), first.data(), first.size()),
                  static_cast<ssize_t>(first.size()));
        ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, POLLIN, 0),
                  ClientTerminalRouteOutcome::routed);
        ASSERT_TRUE(
            own->get().enqueue(*selection, {terminal->client}, commands::CommandSource::submitted));
        if (!undecoded_suffix) {
            ASSERT_EQ(::write(terminal->master.get(), "second\n", 7), 7);
            ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, POLLIN, 0),
                      ClientTerminalRouteOutcome::routed);
        }
        ASSERT_TRUE(test::advance_client_commands(server, terminal->client));
        if (undecoded_suffix) {
            EXPECT_TRUE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
            ASSERT_EQ(test::route_client_io(server, terminal->client, 0, 0),
                      ClientTerminalRouteOutcome::routed);
        }
        EXPECT_TRUE(server.pane_pty_write_pending(session->pane));
        const auto target = server.window(second->window);
        ASSERT_TRUE(target);
        EXPECT_TRUE(server.pane_pty_write_pending(target->pane));
        ASSERT_TRUE(test::await_pane_output(server, target->pane, "second"));
        ASSERT_TRUE(
            test::await_pane_output(server, session->pane, undecoded_suffix ? "aaaa" : "first"));
        const auto original = server.read_pane_output(session->pane);
        ASSERT_TRUE(original);
        EXPECT_EQ(original->find("second"), std::string::npos);
    }
}

/** @brief Consuming an admitted key preserves the original timeout for an incomplete suffix. */
TEST(ClientKeyOrdering, ExecutionPreservesSuffixDecoderDeadline) {
    using namespace std::chrono_literals;
    Server server;
    const auto session = server.create_session("key-deadline", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = test::attach_terminal(server, session->id);
    ASSERT_TRUE(terminal);
    const auto start = TerminalKeyDecoder::Clock::time_point{};
    ASSERT_EQ(::write(terminal->master.get(), "a\x1b", 2), 2);
    ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, POLLIN, 0, start),
              ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(ClientTerminalRouting::capture(server).front().key_deadline, start + 10ms);
    ASSERT_TRUE(test::advance_client_commands(server, terminal->client));
    EXPECT_EQ(ClientTerminalRouting::capture(server).front().key_deadline, start + 10ms);
    EXPECT_FALSE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
    ASSERT_EQ(test::route_client_io(server, terminal->client, 0, 0, start + 10ms),
              ClientTerminalRouteOutcome::routed);
    EXPECT_FALSE(ClientTerminalRouting::capture(server).front().key_deadline);
}

/** @brief Requested departure suppresses already queued keyboard input before lifecycle completion.
 */
TEST(ClientKeyOrdering, RequestedDetachDiscardsQueuedKeys) {
    Server server;
    const auto session = server.create_session("key-departure", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = test::attach_terminal(server, session->id);
    ASSERT_TRUE(terminal);
    ASSERT_EQ(::write(terminal->master.get(), "\x02%", 2), 2);
    ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    ASSERT_TRUE(RequestClientDetach::execute(server, {terminal->client}));
    ASSERT_TRUE(test::advance_client_commands(server, terminal->client));
    EXPECT_EQ(server.panes(session->window)->size(), 1U);
    const auto queue = ClientCommandQueue::borrow(server, terminal->client);
    ASSERT_TRUE(queue);
    EXPECT_TRUE(queue->get().empty());
    EXPECT_TRUE(ClientTerminalRouting::capture(server).empty());
    ASSERT_TRUE(StockClientLifecycle::complete_detach(server, terminal->client));
}

/** @brief Old callbacks cannot consume replacement input after cancellation or reattachment. */
TEST(ClientKeyOrdering, CancelledKeysDoNotAliasNewInput) {
    for (const bool detach : {false, true}) {
        SCOPED_TRACE(detach);
        Server server;
        const auto session = server.create_session("key-cancel", "/bin/cat");
        ASSERT_TRUE(session);
        const auto terminal = test::attach_terminal(server, session->id);
        ASSERT_TRUE(terminal);
        const auto queue = ClientCommandQueue::borrow(server, terminal->client);
        ASSERT_TRUE(queue);
        ASSERT_EQ(::write(terminal->master.get(), "\x02%", 2), 2);
        ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, POLLIN, 0),
                  ClientTerminalRouteOutcome::routed);
        if (detach) {
            ASSERT_TRUE(server.detach_client(terminal->client));
            ASSERT_TRUE(server.attach_client(terminal->client, session->id));
        } else {
            queue->get().clear();
        }
        ASSERT_EQ(::write(terminal->master.get(), "\x02\"", 2), 2);
        ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, POLLIN, 0),
                  ClientTerminalRouteOutcome::routed);
        if (detach) {
            const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
            for (unsigned old = 0; old < 2; ++old) {
                const auto event = queue->get().advance_one(server, &catalog);
                ASSERT_TRUE(event && event->outcome);
                EXPECT_EQ(server.panes(session->window)->size(), 1U);
            }
        }
        ASSERT_TRUE(test::advance_client_commands(server, terminal->client));
        EXPECT_EQ(server.panes(session->window)->size(), 2U);
        EXPECT_TRUE(queue->get().empty());
    }
}

/** @brief Rejected admission wakes when capacity returns, without requiring another keystroke. */
TEST(ClientKeyOrdering, CapacityReleaseResumesRetainedKeys) {
    Server server;
    const auto session = server.create_session("key-capacity", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = test::attach_terminal(server, session->id);
    ASSERT_TRUE(terminal);
    const auto own = ClientCommandQueue::borrow(server, terminal->client);
    ASSERT_TRUE(own);
    auto &queue = own->get();
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto filler =
        commands::CommandList::from_control_text(catalog, "has-session -t key-capacity");
    ASSERT_TRUE(filler);
    for (std::size_t index = 0; index < commands::command_queue_item_limit; ++index)
        ASSERT_TRUE(queue.enqueue(*filler, {terminal->client}, commands::CommandSource::submitted));
    ASSERT_EQ(::write(terminal->master.get(), "\x02%", 2), 2);
    ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    EXPECT_FALSE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
    EXPECT_EQ(server.panes(session->window)->size(), 1U);
    ASSERT_TRUE(test::advance_client_commands(server, terminal->client));
    EXPECT_TRUE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
    ASSERT_EQ(test::route_client_io(server, terminal->client, 0, 0),
              ClientTerminalRouteOutcome::routed);
    EXPECT_EQ(server.panes(session->window)->size(), 2U);
    EXPECT_FALSE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
}
/** @brief A whole multibyte key waits for PTY capacity while an independent command queue
 * progresses. */
TEST(ClientKeyOrdering, PtyBackpressurePreservesWholeKeysAndOtherClients) {
    Server server;
    const auto session = server.create_session("key-pty-capacity", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = test::attach_terminal(server, session->id);
    ASSERT_TRUE(terminal);
    ASSERT_TRUE(server.set_paste_buffer("prefill", std::string(262143, 'x')));
    ASSERT_TRUE(server.paste_buffer_into_pane("prefill", session->pane));
    const auto own = ClientCommandQueue::borrow(server, terminal->client);
    ASSERT_TRUE(own);
    const std::string input = "\xe7\x95\x8c";
    ASSERT_EQ(::write(terminal->master.get(), input.data(), input.size()),
              static_cast<ssize_t>(input.size()));
    ASSERT_EQ(test::route_client_io(server, terminal->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    EXPECT_TRUE(own->get().waiting());
    EXPECT_FALSE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
    ASSERT_TRUE(server.send_pane_input(session->pane, "x"));
    commands::CommandQueue other;
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto independent =
        commands::CommandList::from_control_text(catalog, "set-buffer -b independent responsive");
    ASSERT_TRUE(independent);
    ASSERT_TRUE(other.enqueue(*independent, {}, commands::CommandSource::submitted));
    const auto event = other.advance_one(server, &catalog);
    ASSERT_TRUE(event && event->outcome);
    EXPECT_EQ(*server.read_paste_buffer("independent"), "responsive");
    server.advance_pane_pty_io(session->pane);
    ASSERT_TRUE(test::advance_client_commands(server, terminal->client));
    EXPECT_TRUE(own->get().empty());
    EXPECT_FALSE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
}
/** @brief Prompt consumption retires rejected admission readiness instead of keeping the daemon
 * runnable. */
TEST(ClientKeyOrdering, PromptConsumptionClearsAdmissionReadiness) {
    Server server;
    const auto session = server.create_session("key-prompt-capacity", "/bin/cat");
    ASSERT_TRUE(session);
    const auto terminal = test::attach_terminal(server, session->id);
    ASSERT_TRUE(terminal);
    const auto own = ClientCommandQueue::borrow(server, terminal->client);
    ASSERT_TRUE(own);
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto filler =
        commands::CommandList::from_control_text(catalog, "has-session -t key-prompt-capacity");
    const auto prompt = commands::CommandList::from_control_text(catalog, "command-prompt");
    ASSERT_TRUE(filler && prompt);
    for (std::size_t index = 0; index < commands::command_queue_item_limit; ++index)
        ASSERT_TRUE(
            own->get().enqueue(*filler, {terminal->client}, commands::CommandSource::submitted));
    ASSERT_EQ(::write(terminal->master.get(), "x", 1), 1);
    ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, POLLIN, 0),
              ClientTerminalRouteOutcome::routed);
    commands::CommandQueue external;
    ASSERT_TRUE(external.enqueue(*prompt, {terminal->client}, commands::CommandSource::submitted));
    const auto opened = external.advance_one(server, &catalog);
    ASSERT_TRUE(opened && opened->outcome && external.waiting());
    ASSERT_TRUE(test::advance_client_commands(server, terminal->client));
    ASSERT_EQ(ClientTerminalRouting::route_ready_io(server, terminal->client, 0, 0),
              ClientTerminalRouteOutcome::routed);
    EXPECT_TRUE(own->get().empty());
    EXPECT_TRUE(external.waiting());
    EXPECT_FALSE(ClientTerminalRouting::capture(server).front().key_routing_deferred);
    EXPECT_FALSE(ClientTerminalRouting::capture(server).front().key_deadline);
}
} // namespace tmux_cxx
