#include "commands/command_catalog.hpp"
#include "pane/pane_exit.hpp"
#include "protocol/native/framing.hpp"
#include "server/api_catalogs.hpp"
#include "server/server_command_queue.hpp"

#include <tmux_cxx/pane/operations/wait_pane_output.hpp>
#include <tmux_cxx/server/server.hpp>

#include <algorithm>
#include <chrono>
#include <gtest/gtest.h>
#include <poll.h>

namespace tmux_cxx {
namespace {
/** @brief Drive owned PTYs and child readiness until final output can be published. */
Result<std::vector<PaneOutputCursor>> await_pane_exit(Server &server) {
    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + std::chrono::milliseconds(500);
    for (;;) {
        for (const auto &[pane, descriptor] : server.pane_pty_descriptors()) {
            (void)descriptor;
            server.advance_pane_pty_io(pane);
        }
        server.reap_pane_programs();
        auto ready = PaneExit::collect_ready(server);
        if (!ready || !ready->empty())
            return ready;
        const auto remaining =
            std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now()).count();
        if (remaining <= 0)
            return std::unexpected(TmuxError{TmuxErrorCode::timeout, "pane exit was not ready"});
        std::vector<pollfd> descriptors;
        for (const auto &[pane, descriptor] : server.pane_pty_descriptors()) {
            const short events = POLLIN | (server.pane_pty_write_pending(pane) ? POLLOUT : 0);
            descriptors.push_back({descriptor, events, 0});
        }
        for (const auto descriptor : server.pane_program_readiness_descriptors())
            descriptors.push_back({descriptor, POLLIN, 0});
        if (!PaneExit::has_runnable_work(server) &&
            ::poll(descriptors.data(), descriptors.size(), static_cast<int>(remaining)) <= 0)
            return std::unexpected(
                TmuxError{TmuxErrorCode::timeout, "pane exit readiness expired"});
    }
}
} // namespace

/** @brief Publish final bytes before removing all memberships and restoring a surviving session's
 * previous window. */
TEST(PaneExit, FinalOutputPrecedesSharedWindowRetirement) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    Server server;
    const auto exiting = server.create_session("exiting", "printf 'final-bytes'; exit 7");
    ASSERT_TRUE(exiting);
    const auto programs = server.pane_program_readiness_descriptors();
    ASSERT_EQ(programs.size(), 1U);
    const auto surviving = server.create_session("surviving", "/bin/cat");
    ASSERT_TRUE(surviving);
    const auto linked = server.link_window(exiting->window, surviving->id, 4);
    ASSERT_TRUE(linked);
    ASSERT_TRUE(server.select_window(linked->id));
    auto waiting = WaitPaneOutput::execute(server, {exiting->pane, "final-bytes", 500});
    ASSERT_TRUE(waiting);
    ASSERT_TRUE(std::holds_alternative<protocol::native::PendingReply>(*waiting));

    pollfd completed{programs.front(), POLLIN, 0};
    ASSERT_EQ(::poll(&completed, 1, 500), 1);
    server.reap_pane_programs();
    EXPECT_TRUE(PaneExit::collecting_output(server, exiting->pane));
    const auto ready = PaneExit::collect_ready(server);
    ASSERT_TRUE(ready);
    ASSERT_EQ(ready->size(), 1U);
    EXPECT_EQ(ready->front().pane, exiting->pane);
    EXPECT_TRUE(PaneExit::output_drained(server, exiting->pane));
    EXPECT_TRUE(server.pane_status(exiting->pane)->dead);
    EXPECT_EQ(server.sessions().size(), 2U);
    auto &pending = std::get<protocol::native::PendingReply>(*waiting);
    const auto published = pending.resume(server);
    ASSERT_TRUE(published);
    ASSERT_TRUE(*published);
    protocol::native::NativePayloadReader payload(**published);
    EXPECT_EQ(payload.string(), "final-bytes");
    auto wrong_owner = ready->front();
    wrong_owner.server_instance = "another-server";
    const auto rejected = PaneExit::commit_ready(server, wrong_owner);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, TmuxErrorCode::wrong_server);
    auto stale_tail = ready->front();
    --stale_tail.offset;
    EXPECT_FALSE(PaneExit::commit_ready(server, stale_tail));
    ASSERT_TRUE(server.window(exiting->window));

    auto &queue = ServerCommandQueue::borrow(server);
    while (!queue.empty())
        ASSERT_TRUE(ServerCommandQueue::advance_one(server, catalogs->stock_commands));
    ASSERT_TRUE(PaneExit::commit_ready(server, ready->front()));
    std::vector<commands::CommandQueueEvent> events;
    while (!queue.empty()) {
        auto event = ServerCommandQueue::advance_one(server, catalogs->stock_commands);
        ASSERT_TRUE(event && event->hook);
        events.push_back(std::move(*event));
    }
    ASSERT_EQ(events.size(), 3U);
    EXPECT_EQ(events[0].hook->description.name, "window-layout-changed");
    EXPECT_EQ(std::get<WindowHookSubject>(events[0].hook->subject).id, exiting->window);
    EXPECT_EQ(events[1].hook->description.name, "session-closed");
    EXPECT_EQ(events[2].hook->description.name, "session-window-changed");

    ASSERT_EQ(server.sessions().size(), 1U);
    EXPECT_EQ(server.sessions().front().id, surviving->id);
    EXPECT_EQ(server.sessions().front().link, surviving->link);
    EXPECT_EQ(server.sessions().front().pane, surviving->pane);
    EXPECT_FALSE(server.window(exiting->window));
    EXPECT_FALSE(server.pane_status(exiting->pane));
    EXPECT_FALSE(PaneExit::collecting_output(server, exiting->pane));
    EXPECT_FALSE(PaneExit::has_runnable_work(server));
    EXPECT_TRUE(server.send_pane_input(surviving->pane, "still-live\n"));
}

/** @brief A retired pane invalidates queued layout and relative-pane defaults even while its window
 * remains live. */
TEST(PaneExit, LayoutDefaultDiscardsRetiredPane) {
    Server server;
    const auto &catalog = ServerApiCatalogs::borrow(server).stock_commands;
    const auto source = server.create_session("layout-retired", "/bin/cat");
    ASSERT_TRUE(source);
    const auto exiting =
        server.split_pane(source->pane, PaneSplitOrientation::left_right, "exit 0");
    ASSERT_TRUE(exiting);
    commands::CommandContext context{
        std::nullopt,
        commands::CommandTarget{source->id, source->link, source->window, exiting->id}};
    commands::CommandInvocation invocation{server, context};
    const auto ready = await_pane_exit(server);
    ASSERT_TRUE(ready);
    ASSERT_EQ(ready->size(), 1U);
    ASSERT_EQ(ready->front().pane, exiting->id);
    ASSERT_TRUE(PaneExit::commit_ready(server, ready->front()));
    const auto other = server.create_session("layout-live", "/bin/cat");
    ASSERT_TRUE(other);
    ASSERT_TRUE(server.split_pane(other->pane, PaneSplitOrientation::left_right, "/bin/cat"));
    const auto before = server.window(source->window)->revision;
    const std::vector<std::string> select{"select-layout", "even-vertical"};
    ASSERT_TRUE(catalog.invoke(invocation, select));
    const std::vector<std::string> zoom{"resize-pane", "-Z", "-t", ":.+"};
    ASSERT_TRUE(catalog.invoke(invocation, zoom));
    EXPECT_EQ(server.window_zoom(other->window)->pane, other->pane);
    EXPECT_EQ(server.window(source->window)->revision, before);
    EXPECT_EQ(server.panes(other->window)->front().columns, 80U);
    ASSERT_TRUE(context.current);
    EXPECT_EQ(context.current->window_link, source->link);
    EXPECT_EQ(context.current->pane, exiting->id);
}

/** @brief Reclaim a completed split leaf while preserving linked views and a surviving zoom target.
 */
TEST(PaneExit, SplitRemovalPreservesSurvivorAndZoomOwnership) {
    const auto catalogs = build_server_api_catalogs();
    ASSERT_TRUE(catalogs);
    for (const bool zoom_survivor : {false, true}) {
        Server server;
        const auto session = server.create_session("split", "/bin/cat");
        ASSERT_TRUE(session);
        const auto exiting = server.split_pane(session->pane, PaneSplitOrientation::left_right,
                                               "printf 'split-final'; exit 0");
        ASSERT_TRUE(exiting);
        const auto other = server.create_session("linked", "/bin/cat");
        ASSERT_TRUE(other);
        const auto linked = server.link_window(session->window, other->id, 2);
        ASSERT_TRUE(linked);
        ASSERT_TRUE(server.toggle_pane_zoom(zoom_survivor ? session->pane : exiting->id));
        ASSERT_TRUE(server.enter_copy_mode(exiting->id));
        const auto ready = await_pane_exit(server);
        ASSERT_TRUE(ready);
        ASSERT_EQ(ready->size(), 1U);

        auto &queue = ServerCommandQueue::borrow(server);
        while (!queue.empty())
            ASSERT_TRUE(ServerCommandQueue::advance_one(server, catalogs->stock_commands));
        ASSERT_TRUE(PaneExit::commit_ready(server, ready->front()));
        std::vector<commands::CommandQueueEvent> events;
        while (!queue.empty()) {
            auto event = ServerCommandQueue::advance_one(server, catalogs->stock_commands);
            ASSERT_TRUE(event && event->hook);
            events.push_back(std::move(*event));
        }
        ASSERT_EQ(events.size(), zoom_survivor ? 2U : 4U);
        EXPECT_EQ(events[0].hook->description.name, "window-layout-changed");
        if (!zoom_survivor) {
            EXPECT_EQ(events[1].hook->description.name, "window-layout-changed");
            EXPECT_EQ(events[1].hook->target->pane, exiting->id);
            EXPECT_EQ(events[2].hook->description.name, "window-pane-changed");
            EXPECT_EQ(events[2].hook->target->pane, session->pane);
        }
        EXPECT_EQ(events.back().hook->description.name, "pane-mode-changed");
        const auto &subject = std::get<PaneHookSubject>(events.back().hook->subject);
        EXPECT_EQ(subject.id, exiting->id);
        EXPECT_EQ(subject.window.id, session->window);

        const auto panes = server.panes(session->window);
        ASSERT_TRUE(panes);
        ASSERT_EQ(panes->size(), 1U);
        EXPECT_EQ(panes->front().id, session->pane);
        EXPECT_TRUE(panes->front().active);
        EXPECT_EQ(panes->front().rows, 24U);
        EXPECT_EQ(panes->front().columns, 80U);
        EXPECT_EQ(server.window(linked->window)->id, session->window);
        const auto zoom = server.window_zoom(session->window);
        ASSERT_TRUE(zoom);
        EXPECT_EQ(zoom->pane, zoom_survivor ? std::optional{session->pane} : std::nullopt);
        EXPECT_FALSE(server.pane_status(exiting->id));
    }
}

/** @brief Retain more than one servicing budget of final bytes until an admitted output waiter
 * receives its marker. */
TEST(PaneExit, FinalOutputDrainsAcrossTurnsBeforeRemoval) {
    Server server;
    const auto session = server.create_session(
        "large-final", "head -c 98304 /dev/zero | tr '\\000' x; printf 'FINAL-DRAIN'; exit 0");
    ASSERT_TRUE(session);
    auto waiting = WaitPaneOutput::execute(server, {session->pane, "FINAL-DRAIN", 500});
    ASSERT_TRUE(waiting);
    ASSERT_TRUE(std::holds_alternative<protocol::native::PendingReply>(*waiting));
    const auto ready = await_pane_exit(server);
    ASSERT_TRUE(ready);
    ASSERT_EQ(ready->size(), 1U);
    const auto output = server.read_pane_output(session->pane);
    ASSERT_TRUE(output);
    EXPECT_EQ(*output, std::string(98304, 'x') + "FINAL-DRAIN");
    const auto published = std::get<protocol::native::PendingReply>(*waiting).resume(server);
    ASSERT_TRUE(published);
    ASSERT_TRUE(*published);
    protocol::native::NativePayloadReader payload(**published);
    EXPECT_EQ(payload.string(), *output);
    const auto unmatched = WaitPaneOutput::execute(server, {session->pane, "absent", 500});
    ASSERT_FALSE(unmatched);
    EXPECT_EQ(unmatched.error().code, TmuxErrorCode::closed);
    ASSERT_TRUE(PaneExit::commit_ready(server, ready->front()));
    EXPECT_TRUE(server.sessions().empty());
    EXPECT_TRUE(server.pane_program_readiness_descriptors().empty());
}
} // namespace tmux_cxx
