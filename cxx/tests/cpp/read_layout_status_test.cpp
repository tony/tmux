#include <tmux_cxx/pane/operations/read_pane_status.hpp>
#include <tmux_cxx/server/server.hpp>
#include <tmux_cxx/window/operations/read_window_layout.hpp>

#include "protocol/native/framing.hpp"
#include "terminal/terminal_state.hpp"
#include "window/layout.hpp"

#include <gtest/gtest.h>
#include <poll.h>

namespace tmux_cxx {
/** @brief Serialize leaf identities and nested partitions with tmux's checksum and geometric order.
 */
TEST(ReadWindowLayout, CanonicalDumpAndSharedZoomBacking) {
    WindowLayout singleton(PaneId{5}, {24, 80});
    EXPECT_EQ(singleton.dump(), "b262,80x24,0,0,5");
    WindowLayout split(PaneId{1}, {24, 80});
    ASSERT_TRUE(split.split(PaneId{1}, PaneId{2}, PaneSplitOrientation::left_right));
    EXPECT_EQ(split.dump(), "020a,80x24,0,0{40x24,0,0,1,39x24,41,0,2}");
    ASSERT_TRUE(split.split(PaneId{2}, PaneId{3}, PaneSplitOrientation::top_bottom));
    EXPECT_EQ(split.dump(), "1780,80x24,0,0{40x24,0,0,1,39x24,41,0[39x12,41,0,2,39x11,41,13,3]}");

    Server server;
    const auto session = server.create_session("layout-facts", "/bin/cat");
    const auto other = server.create_session("layout-membership", "/bin/cat");
    ASSERT_TRUE(session);
    ASSERT_TRUE(other);
    ASSERT_TRUE(server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat"));
    const auto membership = server.link_window(session->window, other->id, 7);
    ASSERT_TRUE(membership);
    const auto before = server.window_layout(session->window);
    ASSERT_TRUE(before);
    EXPECT_EQ(before->server_instance, server.server_instance());
    EXPECT_EQ(before->window, session->window);
    EXPECT_EQ(before->layout, before->visible_layout);
    EXPECT_EQ(server.window_layout(membership->window)->layout, before->layout);
    ASSERT_TRUE(server.toggle_pane_zoom(session->pane));
    const auto zoomed = server.window_layout(session->window);
    ASSERT_TRUE(zoomed);
    EXPECT_EQ(zoomed->layout, before->layout);
    EXPECT_NE(zoomed->visible_layout, zoomed->layout);
    EXPECT_TRUE(
        zoomed->visible_layout.ends_with(",80x24,0,0," + std::to_string(session->pane.value)));
    EXPECT_GT(zoomed->revision, before->revision);
    EXPECT_EQ(server.window_layout(session->window)->revision, zoomed->revision);
    const auto missing = server.window_layout(WindowId{999});
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().code, TmuxErrorCode::not_found);
}

/** @brief Measure live terminal allocations and retained primary history without capturing or
 * mutating the parser. */
TEST(ReadPaneStatus, HistoryUsageTracksAllocationAndPrimaryRetention) {
    terminal::TerminalState terminal({2, 4}, 1);
    const auto initial = terminal.history_usage();
    EXPECT_EQ(initial.lines, 0U);
    EXPECT_EQ(initial.limit, 1U);
    EXPECT_GT(initial.allocated_bytes, 0U);
    ASSERT_TRUE(terminal.ingest_program_output("one\r\ntwo\r\nthree"));
    const auto retained = terminal.history_usage();
    EXPECT_EQ(retained.lines, 1U);
    EXPECT_GT(retained.allocated_bytes, initial.allocated_bytes);
    const auto revision = terminal.revision();
    EXPECT_EQ(terminal.history_usage().allocated_bytes, retained.allocated_bytes);
    EXPECT_EQ(terminal.revision(), revision);
    ASSERT_TRUE(terminal.ingest_program_output("\x1b[?1049h"));
    EXPECT_EQ(terminal.history_snapshot().history_lines, 0U);
    EXPECT_EQ(terminal.history_usage().lines, 1U);
    ASSERT_TRUE(terminal.ingest_program_output("\x1b[?1049l"));
    const auto before_resize = terminal.history_usage();
    ASSERT_TRUE(terminal.resize({2, 8}));
    EXPECT_GT(terminal.history_usage().allocated_bytes, before_resize.allocated_bytes);
    ASSERT_TRUE(terminal.resize({2, 4}));
    EXPECT_EQ(terminal.history_usage().allocated_bytes, before_resize.allocated_bytes);
}

/** @brief Require both drained PTY closure and collected child status before reporting a retained
 * pane dead. */
TEST(ReadPaneStatus, DeadRequiresClosedPtyAndCollectedExitStatus) {
    for (const bool collect_first : {false, true}) {
        Server server;
        const auto session = server.create_session("status-eof", "printf 'retained'; exit 7");
        ASSERT_TRUE(session);
        const auto descriptors = server.pane_program_readiness_descriptors();
        ASSERT_EQ(descriptors.size(), 1U);
        pollfd exited{descriptors.front(), POLLIN, 0};
        ASSERT_EQ(::poll(&exited, 1, 500), 1);
        ASSERT_NE(exited.revents & POLLIN, 0);
        if (collect_first) {
            server.reap_pane_programs();
        } else {
            server.advance_pane_pty_io(session->pane);
        }
        const auto incomplete = server.pane_status(session->pane);
        ASSERT_TRUE(incomplete);
        EXPECT_FALSE(incomplete->dead);
        EXPECT_EQ(incomplete->server_instance, server.server_instance());
        EXPECT_EQ(incomplete->pane, session->pane);
        EXPECT_EQ(incomplete->history_size, 0U);
        EXPECT_EQ(incomplete->history_limit, 1000U);
        EXPECT_GT(incomplete->history_bytes, 0U);
        if (collect_first) {
            server.advance_pane_pty_io(session->pane);
        } else {
            server.reap_pane_programs();
        }
        const auto complete = server.pane_status(session->pane);
        ASSERT_TRUE(complete);
        EXPECT_TRUE(complete->dead);
        EXPECT_GT(complete->revision, incomplete->revision);
        EXPECT_EQ(server.pane_status(session->pane)->revision, complete->revision);
        EXPECT_TRUE(server.pane_pty_descriptors().empty());
        const auto missing = server.pane_status(PaneId{999});
        ASSERT_FALSE(missing);
        EXPECT_EQ(missing.error().code, TmuxErrorCode::not_found);
    }
}

/** @brief Preserve owner, target, field widths, closed dead encoding, and query freshness in both
 * new reply schemas. */
TEST(ReadLayoutStatus, NativePayloadFieldOrder) {
    protocol::native::NativePayloadWriter arguments;
    arguments.u64(12);
    protocol::native::NativePayloadReader window_arguments(arguments.bytes);
    EXPECT_EQ(ReadWindowLayout::read(window_arguments).window, WindowId{12});
    EXPECT_TRUE(window_arguments.finished());
    protocol::native::NativePayloadReader pane_arguments(arguments.bytes);
    EXPECT_EQ(ReadPaneStatus::read(pane_arguments).pane, PaneId{12});
    EXPECT_TRUE(pane_arguments.finished());

    const auto window_reply =
        ReadWindowLayout::write({"owner", WindowId{12}, "saved", "visible", 9});
    protocol::native::NativePayloadReader window_payload(
        std::get<protocol::native::Bytes>(window_reply));
    EXPECT_EQ(window_payload.string(), "owner");
    EXPECT_EQ(window_payload.u64(), 12U);
    EXPECT_EQ(window_payload.string(), "saved");
    EXPECT_EQ(window_payload.string(), "visible");
    EXPECT_EQ(window_payload.u64(), 9U);
    EXPECT_TRUE(window_payload.finished());
    const auto pane_reply = ReadPaneStatus::write({"owner", PaneId{12}, 3, 7, 123456, true, 10});
    protocol::native::NativePayloadReader pane_payload(
        std::get<protocol::native::Bytes>(pane_reply));
    EXPECT_EQ(pane_payload.string(), "owner");
    EXPECT_EQ(pane_payload.u64(), 12U);
    EXPECT_EQ(pane_payload.u32(), 3U);
    EXPECT_EQ(pane_payload.u32(), 7U);
    EXPECT_EQ(pane_payload.u64(), 123456U);
    EXPECT_EQ(pane_payload.u16(), 1U);
    EXPECT_EQ(pane_payload.u64(), 10U);
    EXPECT_TRUE(pane_payload.finished());
}
} // namespace tmux_cxx
