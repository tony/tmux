#include <tmux_cxx/server/server.hpp>

#include "platform/posix/owned_fd.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <fcntl.h>
#include <gtest/gtest.h>
#include <unistd.h>

namespace tmux_cxx {
/** @brief Preset intent changes metadata without resizing or clearing singleton copy state. */
TEST(WindowLayoutCycle, NamedPresetIntentPreservesSingletonCopyMode) {
    Server server;
    const auto session = server.create_session("layout-intent", "/bin/cat");
    ASSERT_TRUE(session);
    ASSERT_TRUE(server.enter_copy_mode(session->pane));
    ASSERT_TRUE(server.begin_copy_selection(session->pane));
    const auto before = server.window(session->window);
    const auto copy_before = server.copy_mode(session->pane);
    const auto text_before = server.read_pane_text(session->pane);
    ASSERT_TRUE(before);
    ASSERT_TRUE(copy_before);
    ASSERT_TRUE(copy_before->mode);
    ASSERT_TRUE(copy_before->mode->selection);
    ASSERT_TRUE(text_before);
    const auto first = server.select_layout(session->window, WindowLayoutPreset::tiled);
    ASSERT_TRUE(first);
    EXPECT_GT(first->revision, before->revision);
    const auto repeated = server.select_layout(session->window, WindowLayoutPreset::tiled);
    ASSERT_TRUE(repeated);
    EXPECT_EQ(repeated->revision, first->revision);
    const auto distinct = server.select_layout(session->window, WindowLayoutPreset::even_vertical);
    ASSERT_TRUE(distinct);
    EXPECT_GT(distinct->revision, repeated->revision);
    const auto copy_after = server.copy_mode(session->pane);
    ASSERT_TRUE(copy_after);
    ASSERT_TRUE(copy_after->mode);
    ASSERT_TRUE(copy_after->mode->selection);
    EXPECT_EQ(copy_after->display_revision, copy_before->display_revision);
    EXPECT_EQ(copy_after->mode->selection->anchor, copy_before->mode->selection->anchor);
    EXPECT_EQ(copy_after->mode->selection->end, copy_before->mode->selection->end);
    EXPECT_EQ(copy_after->mode->lines, copy_before->mode->lines);
    EXPECT_EQ(server.read_pane_text(session->pane)->revision, text_before->revision);
    EXPECT_EQ(distinct->pane, before->pane);
    EXPECT_EQ(distinct->rows, before->rows);
    EXPECT_EQ(distinct->columns, before->columns);
}

/** @brief Cycle the modern catalog in both directions and retain fresh reverse intent across
 * splitting. */
TEST(WindowLayoutCycle, FreshDirectionsAndSevenPresetWrapping) {
    Server server;
    const auto session = server.create_session("layout-cycle", "/bin/cat");
    ASSERT_TRUE(session);
    const auto second =
        server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(second);
    ASSERT_TRUE(server.split_pane(second->id, PaneSplitOrientation::left_right, "/bin/cat"));
    const auto active = server.window(session->window)->pane;
    const std::array<std::array<std::uint32_t, 4>, 7> main_geometry{{
        {0, 0, 24, 26},
        {0, 0, 8, 80},
        {0, 0, 22, 80},
        {2, 0, 22, 80},
        {0, 0, 24, 78},
        {0, 2, 24, 78},
        {0, 0, 11, 39},
    }};
    for (std::size_t step = 0; step < 14; ++step) {
        const auto next = server.next_layout(session->window);
        ASSERT_TRUE(next);
        const auto panes = server.panes(session->window);
        ASSERT_TRUE(panes);
        ASSERT_EQ(panes->size(), 3U);
        const auto &main = panes->front();
        const auto &expected = main_geometry[step % main_geometry.size()];
        EXPECT_EQ(main.id, session->pane);
        EXPECT_EQ((std::array{main.top, main.left, main.rows, main.columns}), expected);
        EXPECT_EQ(next->pane, active);
    }
    for (std::size_t step = 0; step < 7; ++step) {
        ASSERT_TRUE(server.previous_layout(session->window));
        const auto panes = server.panes(session->window);
        ASSERT_TRUE(panes);
        const auto &main = panes->front();
        const auto &expected =
            main_geometry[(main_geometry.size() + 5 - step) % main_geometry.size()];
        EXPECT_EQ((std::array{main.top, main.left, main.rows, main.columns}), expected);
    }
    const auto fresh = server.create_session("layout-reverse", "/bin/cat");
    ASSERT_TRUE(fresh);
    ASSERT_TRUE(server.previous_layout(fresh->window));
    const auto other = server.split_pane(fresh->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(other);
    ASSERT_TRUE(server.split_pane(other->id, PaneSplitOrientation::left_right, "/bin/cat"));
    ASSERT_TRUE(server.previous_layout(fresh->window));
    EXPECT_EQ(server.panes(fresh->window)->front().left, 2U);
    ASSERT_TRUE(server.next_layout(fresh->window));
    const auto panes = server.panes(fresh->window);
    ASSERT_TRUE(panes);
    EXPECT_EQ(panes->front().rows, 11U);
    EXPECT_EQ(panes->front().columns, 39U);
    const auto before_invalid = server.window(fresh->window)->revision;
    EXPECT_FALSE(
        server.select_layout(fresh->window, std::bit_cast<WindowLayoutPreset>(std::uint32_t{99})));
    EXPECT_EQ(server.window(fresh->window)->revision, before_invalid);
    ASSERT_TRUE(server.next_layout(fresh->window));
    EXPECT_EQ(server.panes(fresh->window)->front().columns, 26U);
    const auto missing_next = server.next_layout(WindowId{});
    const auto missing_previous = server.previous_layout(WindowId{999});
    ASSERT_FALSE(missing_next);
    ASSERT_FALSE(missing_previous);
    EXPECT_EQ(missing_next.error().code, TmuxErrorCode::not_found);
    EXPECT_EQ(missing_previous.error().code, TmuxErrorCode::not_found);
}

/** @brief Linked sessions share cycling intent after manual resizing without changing either
 * session's membership selection. */
TEST(WindowLayoutCycle, ManualResizePreservesSharedWindowChoice) {
    Server server;
    const auto first = server.create_session("layout-owner", "/bin/cat");
    const auto other = server.create_session("layout-linked", "/bin/cat");
    ASSERT_TRUE(first);
    ASSERT_TRUE(other);
    const auto second =
        server.split_pane(first->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(second);
    const auto link = server.link_window(first->window, other->id, 7);
    ASSERT_TRUE(link);
    ASSERT_TRUE(server.select_layout(first->window, WindowLayoutPreset::even_horizontal));
    ASSERT_TRUE(server.resize_pane(first->pane, PaneResizeDirection::right, 4));
    const auto independent = server.window(other->window);
    ASSERT_TRUE(independent);
    const auto cycled = server.next_layout(link->window);
    ASSERT_TRUE(cycled);
    EXPECT_EQ(cycled->id, first->window);
    EXPECT_EQ(cycled->pane, second->id);
    EXPECT_EQ(server.panes(first->window)->front().rows, 12U);
    EXPECT_EQ(server.panes(first->window)->front().columns, 80U);
    const auto sessions = server.sessions();
    const auto first_after = std::ranges::find(sessions, first->id, &SessionSnapshot::id);
    const auto other_after = std::ranges::find(sessions, other->id, &SessionSnapshot::id);
    ASSERT_NE(first_after, sessions.end());
    ASSERT_NE(other_after, sessions.end());
    EXPECT_EQ(first_after->window, first->window);
    EXPECT_EQ(other_after->window, other->window);
    EXPECT_EQ(server.window(other->window)->revision, independent->revision);
}

/** @brief A real later-pane resize failure preserves preset intent, geometry, revisions, and frozen
 * selection until retry succeeds. */
TEST(WindowLayoutCycle, FailedPreparationPreservesChoiceAndCopyMode) {
    Server server;
    const auto session = server.create_session("layout-failure", "/bin/cat");
    ASSERT_TRUE(session);
    const auto second =
        server.split_pane(session->pane, PaneSplitOrientation::left_right, "/bin/cat");
    ASSERT_TRUE(second);
    ASSERT_TRUE(server.select_layout(session->window, WindowLayoutPreset::even_horizontal));
    ASSERT_TRUE(server.enter_copy_mode(session->pane));
    ASSERT_TRUE(server.begin_copy_selection(session->pane));
    const auto copy_before = server.copy_mode(session->pane);
    const auto window_before = server.window(session->window);
    ASSERT_TRUE(copy_before);
    ASSERT_TRUE(copy_before->mode);
    ASSERT_TRUE(copy_before->mode->selection);
    ASSERT_TRUE(window_before);
    const auto descriptors = server.pane_pty_descriptors();
    const auto poisoned =
        std::ranges::find(descriptors, second->id, &std::pair<PaneId, int>::first);
    ASSERT_NE(poisoned, descriptors.end());
    posix::OwnedFd saved{::dup(poisoned->second)};
    posix::OwnedFd non_terminal{::open("/dev/null", O_RDWR | O_CLOEXEC)};
    ASSERT_GE(saved.get(), 0);
    ASSERT_GE(non_terminal.get(), 0);
    ASSERT_EQ(::dup3(non_terminal.get(), poisoned->second, O_CLOEXEC), poisoned->second);
    const auto rejected = server.next_layout(session->window);
    EXPECT_EQ(::dup3(saved.get(), poisoned->second, O_CLOEXEC), poisoned->second);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().code, TmuxErrorCode::io);
    EXPECT_EQ(server.window(session->window)->revision, window_before->revision);
    EXPECT_EQ(server.panes(session->window)->front().rows, 24U);
    const auto copy_after = server.copy_mode(session->pane);
    ASSERT_TRUE(copy_after);
    ASSERT_TRUE(copy_after->mode);
    ASSERT_TRUE(copy_after->mode->selection);
    EXPECT_EQ(copy_after->display_revision, copy_before->display_revision);
    EXPECT_EQ(copy_after->mode->selection->anchor, copy_before->mode->selection->anchor);
    EXPECT_EQ(copy_after->mode->selection->end, copy_before->mode->selection->end);
    EXPECT_EQ(copy_after->mode->lines, copy_before->mode->lines);
    const auto retried = server.next_layout(session->window);
    ASSERT_TRUE(retried);
    EXPECT_EQ(server.panes(session->window)->front().rows, 12U);
    EXPECT_FALSE(server.copy_mode(session->pane)->mode->selection);
}
} // namespace tmux_cxx
